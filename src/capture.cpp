#include "capture.h"
#include "shaders.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <dxgi1_3.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace wide {
namespace {

using namespace winrt;
using namespace winrt::Windows::Graphics;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;
using namespace winrt::Windows::Graphics::DirectX::Direct3D11;

constexpr wchar_t OverlayClass[] = L"WideScreen21.Render";
constexpr auto CaptureFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
constexpr auto WinrtFormat = DirectXPixelFormat::B8G8R8A8UIntNormalized;

struct FrameParameters {
    float sourceSize[2];
    float inset[2];
    Scale pictureScale;
    Scale backdropScale;
    float outputSize[2];
    float sharpness;
    unsigned upscale;
};
static_assert(sizeof(FrameParameters) == 48);

struct OverlayWindow {
    HWND handle = nullptr;
    ~OverlayWindow() {
        if (handle) DestroyWindow(handle);
    }
};

LRESULT CALLBACK OverlayProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    default: return DefWindowProcW(window, message, wParam, lParam);
    }
}

HWND CreateOverlay(HINSTANCE instance, const RECT& bounds) {
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = OverlayProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = OverlayClass;
    if (!RegisterClassW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw_last_error();
    }

    const auto window = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
            WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP,
        OverlayClass, L"WideScreen 21", WS_POPUP,
        bounds.left, bounds.top, bounds.right - bounds.left, bounds.bottom - bounds.top,
        nullptr, nullptr, instance, nullptr);
    check_pointer(window);
    if (!SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA)) {
        const auto error = HRESULT_FROM_WIN32(GetLastError());
        DestroyWindow(window);
        throw_hresult(error);
    }
    return window;
}

com_ptr<ID3DBlob> CompileShader(const char* code, const char* entry, const char* profile) {
    com_ptr<ID3DBlob> result;
    com_ptr<ID3DBlob> errors;
    HRESULT status = D3DCompile(code, std::strlen(code), nullptr, nullptr, nullptr,
        entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, result.put(), errors.put());
    if (FAILED(status) && errors) {
        OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
    }
    check_hresult(status);
    return result;
}

bool SameOptions(Options a, Options b) {
    return a.mode == b.mode && a.upscale == b.upscale && a.detectBorders == b.detectBorders;
}

} // namespace

struct Capture::State {
    OverlayWindow window;
    HWND source = nullptr;
    unsigned width = 0;
    unsigned height = 0;
    RECT bounds{};

    com_ptr<ID3D11Device> device;
    com_ptr<ID3D11DeviceContext> context;
    com_ptr<IDXGISwapChain1> swapChain;
    com_ptr<IDCompositionDevice> composition;
    com_ptr<IDCompositionTarget> compositionTarget;
    com_ptr<IDCompositionVisual> visual;
    com_ptr<ID3D11RenderTargetView> renderTarget;
    com_ptr<ID3D11VertexShader> vertexShader;
    com_ptr<ID3D11PixelShader> pixelShader;
    com_ptr<ID3D11ComputeShader> computeShader;
    com_ptr<ID3D11SamplerState> sampler;
    com_ptr<ID3D11Buffer> constants;
    com_ptr<ID3D11Texture2D> sourceTexture;
    com_ptr<ID3D11ShaderResourceView> sourceView;
    com_ptr<ID3D11Texture2D> sampleTexture;
    com_ptr<ID3D11UnorderedAccessView> sampleView;
    com_ptr<ID3D11Texture2D> readback;

    IDirect3DDevice captureDevice{nullptr};
    GraphicsCaptureItem item{nullptr};
    Direct3D11CaptureFramePool pool{nullptr};
    GraphicsCaptureSession session{nullptr};
    SizeInt32 sourceSize{};
    BorderTracker borders;
    Options options;
    ULONGLONG started = GetTickCount64();
    ULONGLONG nextSample = 0;
    bool pendingSample = false;
    bool hasFrame = false;
    bool redraw = false;
    bool shown = false;

    State(HINSTANCE instance, HWND sourceWindow, const RECT& monitor)
        : source(sourceWindow), width(monitor.right - monitor.left),
          height(monitor.bottom - monitor.top), bounds(monitor) {
        if (!GraphicsCaptureSession::IsSupported()) throw hresult_error(E_NOTIMPL);

        constexpr D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
        check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
            device.put(), nullptr, context.put()));

        window.handle = CreateOverlay(instance, monitor);
        auto dxgiDevice = device.as<IDXGIDevice>();
        CreateOutput(dxgiDevice.get());
        CreateShaders();

        auto rawDevice = com_ptr<IInspectable>();
        check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice.get(), rawDevice.put()));
        captureDevice = rawDevice.as<IDirect3DDevice>();
        auto interop = get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        check_hresult(interop->CreateForWindow(source, guid_of<GraphicsCaptureItem>(), put_abi(item)));
        sourceSize = item.Size();
        CreateSourceTexture();
        pool = Direct3D11CaptureFramePool::CreateFreeThreaded(captureDevice, WinrtFormat, 2, sourceSize);
        session = pool.CreateCaptureSession(item);
        session.IsCursorCaptureEnabled(false);
        session.StartCapture();
        started = GetTickCount64();
    }

    ~State() {
        if (window.handle) ShowWindow(window.handle, SW_HIDE);
        try {
            if (session) session.Close();
        } catch (const hresult_error&) {
        }
        try {
            if (pool) pool.Close();
        } catch (const hresult_error&) {
        }
    }

    void CreateOutput(IDXGIDevice* dxgiDevice) {
        com_ptr<IDXGIAdapter> adapter;
        com_ptr<IDXGIFactory2> factory;
        check_hresult(dxgiDevice->GetAdapter(adapter.put()));
        check_hresult(adapter->GetParent(IID_PPV_ARGS(factory.put())));

        DXGI_SWAP_CHAIN_DESC1 config{};
        config.Width = width;
        config.Height = height;
        config.Format = CaptureFormat;
        config.SampleDesc.Count = 1;
        config.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        config.BufferCount = 2;
        config.Scaling = DXGI_SCALING_STRETCH;
        config.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        config.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        check_hresult(factory->CreateSwapChainForComposition(device.get(), &config, nullptr, swapChain.put()));

        com_ptr<ID3D11Texture2D> buffer;
        check_hresult(swapChain->GetBuffer(0, IID_PPV_ARGS(buffer.put())));
        check_hresult(device->CreateRenderTargetView(buffer.get(), nullptr, renderTarget.put()));

        check_hresult(DCompositionCreateDevice(dxgiDevice, IID_PPV_ARGS(composition.put())));
        check_hresult(composition->CreateTargetForHwnd(window.handle, TRUE, compositionTarget.put()));
        check_hresult(composition->CreateVisual(visual.put()));
        check_hresult(visual->SetContent(swapChain.get()));
        check_hresult(compositionTarget->SetRoot(visual.get()));
        check_hresult(composition->Commit());
    }

    void CreateShaders() {
        const auto vertex = CompileShader(FrameShader, "FullScreenTriangle", "vs_5_0");
        const auto pixel = CompileShader(FrameShader, "DrawFrame", "ps_5_0");
        const auto compute = CompileShader(BorderShader, "SampleBorders", "cs_5_0");
        check_hresult(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(),
            nullptr, vertexShader.put()));
        check_hresult(device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(),
            nullptr, pixelShader.put()));
        check_hresult(device->CreateComputeShader(compute->GetBufferPointer(), compute->GetBufferSize(),
            nullptr, computeShader.put()));

        D3D11_SAMPLER_DESC samplerConfig{};
        samplerConfig.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        samplerConfig.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerConfig.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerConfig.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerConfig.ComparisonFunc = D3D11_COMPARISON_NEVER;
        samplerConfig.MaxLOD = D3D11_FLOAT32_MAX;
        check_hresult(device->CreateSamplerState(&samplerConfig, sampler.put()));

        D3D11_BUFFER_DESC bufferConfig{};
        bufferConfig.ByteWidth = sizeof(FrameParameters);
        bufferConfig.Usage = D3D11_USAGE_DEFAULT;
        bufferConfig.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        check_hresult(device->CreateBuffer(&bufferConfig, nullptr, constants.put()));

        D3D11_TEXTURE2D_DESC sampleConfig{};
        sampleConfig.Width = SampleWidth;
        sampleConfig.Height = SampleHeight;
        sampleConfig.ArraySize = 1;
        sampleConfig.MipLevels = 1;
        sampleConfig.Format = DXGI_FORMAT_R32_UINT;
        sampleConfig.SampleDesc.Count = 1;
        sampleConfig.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        check_hresult(device->CreateTexture2D(&sampleConfig, nullptr, sampleTexture.put()));
        check_hresult(device->CreateUnorderedAccessView(sampleTexture.get(), nullptr, sampleView.put()));
        sampleConfig.Usage = D3D11_USAGE_STAGING;
        sampleConfig.BindFlags = 0;
        sampleConfig.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        check_hresult(device->CreateTexture2D(&sampleConfig, nullptr, readback.put()));
    }

    void CreateSourceTexture() {
        D3D11_TEXTURE2D_DESC config{};
        config.Width = sourceSize.Width;
        config.Height = sourceSize.Height;
        config.ArraySize = 1;
        config.MipLevels = 1;
        config.Format = CaptureFormat;
        config.SampleDesc.Count = 1;
        config.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        sourceView = nullptr;
        sourceTexture = nullptr;
        check_hresult(device->CreateTexture2D(&config, nullptr, sourceTexture.put()));
        check_hresult(device->CreateShaderResourceView(sourceTexture.get(), nullptr, sourceView.put()));
    }

    bool ReadFrame() {
        auto frame = pool.TryGetNextFrame();
        if (!frame) return false;
        if (auto newer = pool.TryGetNextFrame()) frame = std::move(newer);
        const auto size = frame.ContentSize();
        if (size.Width <= 0 || size.Height <= 0) return false;
        if (size.Width != sourceSize.Width || size.Height != sourceSize.Height) {
            frame.Close();
            sourceSize = size;
            pool.Recreate(captureDevice, WinrtFormat, 2, sourceSize);
            CreateSourceTexture();
            borders = {};
            hasFrame = false;
            nextSample = 0;
            return false;
        }

        auto access = frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        com_ptr<ID3D11Texture2D> texture;
        check_hresult(access->GetInterface(IID_PPV_ARGS(texture.put())));
        context->CopyResource(sourceTexture.get(), texture.get());
        return true;
    }

    void ReadSamples(bool useSamples) {
        if (!pendingSample) return;
        D3D11_MAPPED_SUBRESOURCE data{};
        const auto result = context->Map(readback.get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &data);
        if (result == DXGI_ERROR_WAS_STILL_DRAWING) return;
        check_hresult(result);
        if (useSamples) {
            redraw |= borders.Observe(DetectBorders(static_cast<const std::uint32_t*>(data.pData),
                data.RowPitch / sizeof(std::uint32_t)));
        }
        context->Unmap(readback.get(), 0);
        pendingSample = false;
    }

    void QueueSamples(ULONGLONG now) {
        ID3D11ShaderResourceView* sourceResource = sourceView.get();
        ID3D11UnorderedAccessView* destination = sampleView.get();
        context->CSSetShader(computeShader.get(), nullptr, 0);
        context->CSSetShaderResources(0, 1, &sourceResource);
        context->CSSetUnorderedAccessViews(0, 1, &destination, nullptr);
        context->Dispatch((SampleWidth + 7) / 8, (SampleHeight + 7) / 8, 1);
        destination = nullptr;
        sourceResource = nullptr;
        context->CSSetUnorderedAccessViews(0, 1, &destination, nullptr);
        context->CSSetShaderResources(0, 1, &sourceResource);
        context->CopyResource(readback.get(), sampleTexture.get());
        context->Flush();
        pendingSample = true;
        nextSample = now + (borders.Ready() ? 230 : 65);
    }

    void Draw() {
        const auto measured = options.detectBorders ? borders.Current() : Insets{};
        const float x = measured.x ? (measured.x + 0.5f) / SampleWidth : 0.0f;
        const float y = measured.y ? (measured.y + 0.5f) / SampleHeight : 0.0f;
        const float pictureWidth = sourceSize.Width * (1.0f - 2.0f * x);
        const float pictureHeight = sourceSize.Height * (1.0f - 2.0f * y);
        const float aspect = static_cast<float>(width) / height;
        FrameParameters parameters{
            {static_cast<float>(sourceSize.Width), static_cast<float>(sourceSize.Height)},
            {x, y},
            FrameScale(options.mode, pictureWidth, pictureHeight, aspect),
            FrameScale(Mode::Fill, pictureWidth, pictureHeight, aspect),
            {static_cast<float>(width), static_cast<float>(height)},
            0.35f,
            options.upscale
        };

        auto target = renderTarget.get();
        auto buffer = constants.get();
        auto input = sourceView.get();
        auto filter = sampler.get();
        const D3D11_VIEWPORT viewport{0, 0, parameters.outputSize[0], parameters.outputSize[1], 0, 1};
        context->UpdateSubresource(constants.get(), 0, nullptr, &parameters, 0, 0);
        context->OMSetRenderTargets(1, &target, nullptr);
        context->RSSetViewports(1, &viewport);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vertexShader.get(), nullptr, 0);
        context->PSSetShader(pixelShader.get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, &buffer);
        context->PSSetShaderResources(0, 1, &input);
        context->PSSetSamplers(0, 1, &filter);
        context->Draw(3, 0);
        input = nullptr;
        context->PSSetShaderResources(0, 1, &input);

        const auto status = swapChain->Present(0, DXGI_PRESENT_DO_NOT_WAIT);
        if (status == DXGI_ERROR_WAS_STILL_DRAWING) return;
        check_hresult(status);
        redraw = false;
        if (!shown) {
            SetWindowPos(window.handle, HWND_TOPMOST, bounds.left, bounds.top, width, height,
                SWP_NOACTIVATE | SWP_SHOWWINDOW);
            shown = true;
        }
    }

    void Tick(Options settings) {
        const auto now = GetTickCount64();
        const bool fresh = ReadFrame();
        hasFrame |= fresh;
        redraw |= fresh || !SameOptions(options, settings);
        if (settings.detectBorders && !options.detectBorders) nextSample = 0;
        options = settings;
        ReadSamples(options.detectBorders);
        if (hasFrame && options.detectBorders && !pendingSample && now >= nextSample) QueueSamples(now);

        const bool waitingForBorders = options.detectBorders && !borders.Ready() && now - started < 320;
        if (hasFrame && redraw && (shown || !waitingForBorders)) Draw();
        if (!hasFrame && now - started > 3000) throw hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
};

bool FullScreenRect(HWND source, RECT& monitor) {
    if (!IsWindowVisible(source) || IsIconic(source)) return false;
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(MonitorFromWindow(source, MONITOR_DEFAULTTONULL), &info)) return false;
    RECT actual{};
    if (FAILED(DwmGetWindowAttribute(source, DWMWA_EXTENDED_FRAME_BOUNDS, &actual, sizeof(actual))) &&
        !GetWindowRect(source, &actual)) return false;
    monitor = info.rcMonitor;
    return std::abs(actual.left - monitor.left) <= 3 && std::abs(actual.top - monitor.top) <= 3 &&
        std::abs(actual.right - monitor.right) <= 3 && std::abs(actual.bottom - monitor.bottom) <= 3;
}

Capture::Capture(HINSTANCE instance, HWND source, const RECT& monitor)
    : state_(std::make_unique<State>(instance, source, monitor)) {}
Capture::~Capture() = default;
void Capture::Tick(Options options) { state_->Tick(options); }
HWND Capture::Source() const { return state_->source; }

} // namespace wide
