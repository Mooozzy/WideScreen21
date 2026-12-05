#include "layout.h"

#include <algorithm>
#include <cmath>

namespace wide {
namespace {

bool Near(unsigned a, unsigned b, unsigned tolerance) {
    return std::max(a, b) - std::min(a, b) <= tolerance;
}

bool Near(Insets a, Insets b) {
    return Near(a.x, b.x, 1) && Near(a.y, b.y, 1);
}

bool Dark(std::uint32_t value) {
    return value < 24;
}

unsigned FindEdge(const std::uint32_t* samples, std::size_t pitch, bool vertical, bool farSide) {
    const unsigned depth = vertical ? SampleHeight : SampleWidth;
    const unsigned span = vertical ? SampleWidth : SampleHeight;
    const unsigned start = span / 7;
    const unsigned end = span - start;
    const unsigned activeNeeded = (end - start) / 8;
    const unsigned limit = depth * 3 / 10;
    unsigned activeLines = 0;

    for (unsigned offset = 0; offset < limit; ++offset) {
        const unsigned edge = farSide ? depth - offset - 1 : offset;
        unsigned active = 0;
        for (unsigned axis = start; axis < end; ++axis) {
            const auto pixel = vertical ? samples[edge * pitch + axis] : samples[axis * pitch + edge];
            active += !Dark(pixel);
        }
        activeLines = active >= activeNeeded ? activeLines + 1 : 0;
        if (activeLines == 3) {
            return offset - 2;
        }
    }
    return limit;
}

unsigned SymmetricInset(unsigned first, unsigned second, unsigned depth) {
    if (std::min(first, second) < 2 || std::max(first, second) >= depth * 3 / 10) {
        return 0;
    }
    if (!Near(first, second, std::max(2u, depth / 45))) {
        return 0;
    }
    return std::min(first, second);
}

} // namespace

std::optional<Insets> DetectBorders(const std::uint32_t* samples, std::size_t pitch) {
    unsigned lit = 0;
    for (unsigned y = SampleHeight / 4; y < SampleHeight * 3 / 4; ++y) {
        for (unsigned x = SampleWidth / 4; x < SampleWidth * 3 / 4; ++x) {
            lit += samples[y * pitch + x] >= 38;
        }
    }
    // Fades and black frames leave the last reliable border measurement in place.
    if (lit < SampleWidth * SampleHeight / 40) {
        return std::nullopt;
    }
    return Insets{
        SymmetricInset(FindEdge(samples, pitch, false, false), FindEdge(samples, pitch, false, true), SampleWidth),
        SymmetricInset(FindEdge(samples, pitch, true, false), FindEdge(samples, pitch, true, true), SampleHeight)
    };
}

bool BorderTracker::Observe(std::optional<Insets> observation) {
    if (!observation) {
        count_ = 0;
        return false;
    }
    if (ready_ && Near(current_, *observation)) {
        count_ = 0;
        return false;
    }
    if (!count_ || !Near(pending_, *observation)) {
        pending_ = *observation;
        count_ = 1;
        return false;
    }

    ++count_;
    const unsigned required = ready_ && observation->x == 0 && observation->y == 0 ? 4u : 2u;
    if (count_ < required) {
        return false;
    }
    current_ = *observation;
    ready_ = true;
    count_ = 0;
    return true;
}

Scale FrameScale(Mode mode, float sourceWidth, float sourceHeight, float outputAspect) {
    const float ratio = sourceWidth / (sourceHeight * outputAspect);
    switch (mode) {
    case Mode::Fill:
        return {std::max(1.0f, ratio), std::max(1.0f, 1.0f / ratio)};
    case Mode::Ambient:
        return {std::min(1.0f, ratio), std::min(1.0f, 1.0f / ratio)};
    case Mode::Stretch:
        return {1.0f, 1.0f};
    }
    return {1.0f, 1.0f};
}

} // namespace wide
