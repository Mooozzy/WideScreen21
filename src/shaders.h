#pragma once

inline constexpr char FrameShader[] = R"hlsl(
Texture2D<float4> sourceTexture : register(t0);
SamplerState linearClamp : register(s0);

cbuffer FrameParameters : register(b0) {
    float2 sourceSize;
    float2 inset;
    float2 pictureScale;
    float2 backdropScale;
    float2 outputSize;
    float sharpness;
    uint upscale;
};

struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Vertex FullScreenTriangle(uint id : SV_VertexID) {
    Vertex vertex;
    vertex.uv = float2((id << 1) & 2, id & 2);
    vertex.position = float4(vertex.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return vertex;
}

float3 ReadPixel(float2 uv) {
    float2 texel = 1.0 / sourceSize;
    uv = clamp(uv, inset + texel * 0.5, 1.0 - inset - texel * 0.5);
    return sourceTexture.SampleLevel(linearClamp, uv, 0).rgb;
}

// Catmull-Rom reconstruction using bilinear taps for the inner pair of weights.
float3 Reconstruct(float2 uv) {
    float2 pixel = uv * sourceSize - 0.5;
    float2 base = floor(pixel) + 0.5;
    float2 f = frac(pixel);
    float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    float2 w3 = f * f * (-0.5 + 0.5 * f);
    float2 inner = w1 + w2;
    float3 weightsX = float3(w0.x, inner.x, w3.x);
    float3 weightsY = float3(w0.y, inner.y, w3.y);
    float3 samplesX = float3(base.x - 1.0, base.x + w2.x / inner.x, base.x + 2.0) / sourceSize.x;
    float3 samplesY = float3(base.y - 1.0, base.y + w2.y / inner.y, base.y + 2.0) / sourceSize.y;

    float3 color = 0.0;
    [unroll] for (uint y = 0; y < 3; ++y) {
        [unroll] for (uint x = 0; x < 3; ++x) {
            color += ReadPixel(float2(samplesX[x], samplesY[y])) * weightsX[x] * weightsY[y];
        }
    }
    return saturate(color);
}

float2 ToSource(float2 uv, float2 scale) {
    return 0.5 + (uv - 0.5) * (1.0 - 2.0 * inset) / scale;
}

float3 Backdrop(float2 uv) {
    float2 center = ToSource(uv, backdropScale);
    float2 radius = 0.028 * float2(1.0, outputSize.x / outputSize.y);
    float3 blurred = 0.0;
    [unroll] for (int y = -2; y <= 2; ++y) {
        [unroll] for (int x = -2; x <= 2; ++x) {
            float weight = (3.0 - abs(x)) * (3.0 - abs(y));
            blurred += ReadPixel(center + float2(x, y) * radius) * weight;
        }
    }
    return 0.10 + blurred * (0.55 / 81.0);
}

float4 DrawFrame(Vertex vertex) : SV_Target {
    float2 relative = (vertex.uv - 0.5) / pictureScale;
    if (any(abs(relative) > 0.5)) {
        return float4(Backdrop(vertex.uv), 1.0);
    }

    float2 uv = ToSource(vertex.uv, pictureScale);
    float3 color = upscale ? Reconstruct(uv) : ReadPixel(uv);
    if (upscale && sharpness > 0.0) {
        float2 texel = 1.0 / sourceSize;
        float3 left = ReadPixel(uv - float2(texel.x, 0));
        float3 right = ReadPixel(uv + float2(texel.x, 0));
        float3 top = ReadPixel(uv - float2(0, texel.y));
        float3 bottom = ReadPixel(uv + float2(0, texel.y));
        float3 low = min(min(left, right), min(top, bottom));
        float3 high = max(max(left, right), max(top, bottom));
        float3 average = (left + right + top + bottom) * 0.25;
        float3 detail = clamp(color - average, -0.12, 0.12);
        color = clamp(color + detail * sharpness, min(low, color), max(high, color));
    }
    return float4(color, 1.0);
}
)hlsl";

inline constexpr char BorderShader[] = R"hlsl(
Texture2D<float4> sourceTexture : register(t0);
RWTexture2D<uint> outputSamples : register(u0);

[numthreads(8, 8, 1)]
void SampleBorders(uint3 id : SV_DispatchThreadID) {
    uint2 sampleSize;
    outputSamples.GetDimensions(sampleSize.x, sampleSize.y);
    if (any(id.xy >= sampleSize)) {
        return;
    }
    uint2 sourceSize;
    sourceTexture.GetDimensions(sourceSize.x, sourceSize.y);
    uint2 location = uint2((float2(id.xy) + 0.5) / sampleSize * sourceSize);
    float3 color = sourceTexture.Load(int3(location, 0)).rgb;
    outputSamples[id.xy] = uint(max(color.r, max(color.g, color.b)) * 255.0 + 0.5);
}
)hlsl";
