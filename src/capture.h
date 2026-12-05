#pragma once

#include "layout.h"

#include <windows.h>
#include <memory>

namespace wide {

struct Options {
    Mode mode = Mode::Fill;
    bool upscale = true;
    bool detectBorders = true;
};

bool FullScreenRect(HWND source, RECT& monitor);

class Capture {
public:
    Capture(HINSTANCE instance, HWND source, const RECT& monitor);
    ~Capture();
    Capture(const Capture&) = delete;
    Capture& operator=(const Capture&) = delete;

    void Tick(Options options);
    HWND Source() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace wide
