#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace wide {

constexpr unsigned SampleWidth = 320;
constexpr unsigned SampleHeight = 180;

enum class Mode { Fill, Ambient, Stretch };

struct Insets {
    unsigned x = 0;
    unsigned y = 0;
};

struct Scale {
    float x;
    float y;
};

std::optional<Insets> DetectBorders(const std::uint32_t* samples, std::size_t pitch);
Scale FrameScale(Mode mode, float sourceWidth, float sourceHeight, float outputAspect);

class BorderTracker {
public:
    bool Observe(std::optional<Insets> observation);
    Insets Current() const { return current_; }
    bool Ready() const { return ready_; }

private:
    Insets current_{};
    Insets pending_{};
    unsigned count_ = 0;
    bool ready_ = false;
};

} // namespace wide
