#include "capture.h"
#include "ui_text.h"

#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <winrt/base.h>

#include <algorithm>
#include <array>
#include <string>

namespace {

using namespace Gdiplus;
using namespace wide;

constexpr wchar_t AppClass[] = L"WideScreen21.Control";
constexpr wchar_t RegistryKey[] = L"Software\\WideScreen21";
constexpr int UiWidth = 862;
constexpr int UiHeight = 604;
constexpr UINT_PTR WorkTimer = 1;
constexpr int ToggleHotkey = 1;
constexpr int ModeHotkey = 2;
constexpr int IconResource = 101;
constexpr unsigned HotkeyModifiers = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT;

const Color Background(0xff101318);
const Color Panel(0xff171c24);
const Color Surface(0xff1c2330);
const Color Border(0xff303948);
const Color Primary(0xffedf3fa);
const Color Muted(0xffa6b4c6);
const Color Accent(0xff77e4cb);
const Color AccentInk(0xff0d2924);
const Color Warning(0xffffc883);

enum ControlId { FillMode = 100, AmbientMode, StretchMode, Detect, Upscale, Start, Russian, English };
struct Box { int x, y, w, h; };

constexpr std::array<Box, 8> Controls{{
    {533, 190, 303, 45}, {533, 241, 303, 45}, {533, 292, 303, 45},
    {533, 350, 303, 40}, {533, 394, 303, 40}, {26, 465, 208, 53},
    {553, 33, 46, 32}, {599, 33, 46, 32}
}};

void RoundedRect(Graphics& g, Box b, float r, Color fill, Color stroke = Color(0)) {
    GraphicsPath path;
    const float x = static_cast<float>(b.x), y = static_cast<float>(b.y);
    const float w = static_cast<float>(b.w), h = static_cast<float>(b.h), d = r * 2;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
    SolidBrush brush(fill);
    g.FillPath(&brush, &path);
    if (stroke.GetAlpha()) {
        Pen pen(stroke, 1.0f);
        g.DrawPath(&pen, &path);
    }
}

void Label(Graphics& g, const wchar_t* label, RectF rect, float size, Color color,
    bool strong = false, StringAlignment align = StringAlignmentNear) {
    Font font(strong ? L"Segoe UI Semibold" : L"Segoe UI", size, FontStyleRegular, UnitPixel);
    SolidBrush brush(color);
    StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(label, -1, &font, rect, &format, &brush);
}

void Dot(Graphics& g, float x, float y, float radius, Color color) {
    SolidBrush brush(color);
    g.FillEllipse(&brush, x - radius, y - radius, radius * 2, radius * 2);
}

void DrawScene(Graphics& g, RectF picture) {
    LinearGradientBrush sky(picture, Color(0xff193051), Color(0xff4d6f76), LinearGradientModeVertical);
    g.FillRectangle(&sky, picture);
    const auto p = [&picture](float x, float y) {
        return PointF{picture.X + x * picture.Width, picture.Y + y * picture.Height};
    };
    auto peak = [&g, &p](Color color, const std::array<PointF, 8>& normalized) {
        PointF points[8];
        for (size_t i = 0; i < normalized.size(); ++i) points[i] = p(normalized[i].X, normalized[i].Y);
        SolidBrush brush(color);
        g.FillPolygon(&brush, points, ARRAYSIZE(points));
    };
    const auto moon = p(0.69f, 0.28f);
    Dot(g, moon.X, moon.Y, picture.Height * 0.105f, Color(0x367ce6cf));
    Dot(g, moon.X, moon.Y, picture.Height * 0.073f, Color(0xffa2e3d2));
    for (auto star : {p(0.19f, 0.27f), p(0.3f, 0.13f), p(0.51f, 0.21f), p(0.85f, 0.19f)}) {
        Dot(g, star.X, star.Y, 1.2f, Color(0xffb2c8d9));
    }
    peak(Color(0xff476d82), {{{0, 0.72f}, {0.22f, 0.39f}, {0.34f, 0.54f}, {0.57f, 0.34f},
        {0.78f, 0.61f}, {1, 0.49f}, {1, 1}, {0, 1}}});
    peak(Color(0xff2b5268), {{{0, 0.67f}, {0.15f, 0.51f}, {0.36f, 0.76f}, {0.59f, 0.53f},
        {0.82f, 0.71f}, {1, 0.57f}, {1, 1}, {0, 1}}});
    peak(Color(0xff163849), {{{0, 0.75f}, {0.23f, 0.69f}, {0.45f, 0.9f}, {0.55f, 0.8f},
        {0.77f, 0.87f}, {1, 0.72f}, {1, 1}, {0, 1}}});
}

void DrawPreview(Graphics& g, Mode mode, const UiText& text) {
    RoundedRect(g, {26, 149, 486, 284}, 15, Panel, Border);
    Label(g, text.preview, {44, 163, 225, 25}, 15.5f, Primary, true);
    RoundedRect(g, {424, 165, 66, 23}, 7, Surface, Border);
    Label(g, L"21:9", {425, 165, 64, 23}, 12, Accent, true, StringAlignmentCenter);

    const RectF screen(47, 202, 444, 186);
    const auto state = g.Save();
    g.SetClip(screen);
    const auto scale = FrameScale(mode, 16, 9, screen.Width / screen.Height);
    const RectF scene(screen.X + screen.Width * (1 - scale.x) * 0.5f,
        screen.Y + screen.Height * (1 - scale.y) * 0.5f, screen.Width * scale.x, screen.Height * scale.y);
    if (mode == Mode::Ambient) {
        LinearGradientBrush glow(screen, Color(0xff27364e), Color(0xff29494a), LinearGradientModeVertical);
        g.FillRectangle(&glow, screen);
    }
    DrawScene(g, scene);
    g.Restore(state);
    Pen frame(Color(0xff34465a), 1.0f);
    g.DrawRectangle(&frame, screen.X, screen.Y, screen.Width, screen.Height);
    Label(g, text.modeDetails[static_cast<int>(mode)], {47, 396, 444, 24}, 13, Muted);
}

void Key(Graphics& g, int x, int y, int width, const wchar_t* key) {
    RoundedRect(g, {x, y, width, 24}, 5, Surface, Border);
    Label(g, key, {static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), 24},
        12, Primary, true, StringAlignmentCenter);
}

void Stroke(Graphics& g, float x1, float y1, float x2, float y2, Color color, float width = 1) {
    Pen pen(color, width);
    g.DrawLine(&pen, x1, y1, x2, y2);
}

void Logo(Graphics& g) {
    RoundedRect(g, {26, 24, 50, 44}, 12, Color(0xff1c3538), Color(0xff30615c));
    RoundedRect(g, {36, 36, 30, 17}, 3, Color(0xff1c3538), Accent);
    Stroke(g, 41, 45, 46, 45, Accent, 1.4f);
    Stroke(g, 56, 45, 61, 45, Accent, 1.4f);
    Stroke(g, 46, 56, 56, 56, Accent, 1.4f);
}

DWORD Preference(const wchar_t* value, DWORD fallback) {
    DWORD size = sizeof(fallback);
    RegGetValueW(HKEY_CURRENT_USER, RegistryKey, value, RRF_RT_REG_DWORD, nullptr, &fallback, &size);
    return fallback;
}

void SetPreference(const wchar_t* value, DWORD setting) {
    RegSetKeyValueW(HKEY_CURRENT_USER, RegistryKey, value, REG_DWORD, &setting, sizeof(setting));
}

RECT WindowBounds(unsigned dpi) {
    RECT rect{0, 0, MulDiv(UiWidth, dpi, 96), MulDiv(UiHeight, dpi, 96)};
    AdjustWindowRectExForDpi(&rect, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0, dpi);
    return rect;
}

struct App {
    HINSTANCE instance = nullptr;
    HWND window = nullptr;
    std::array<HWND, Controls.size()> buttons{};
    unsigned dpi = 96;
    Options options;
    Language language = Language::Russian;
    std::unique_ptr<Capture> capture;
    RECT targetMonitor{};
    ULONGLONG nextWindowCheck = 0;
    ULONGLONG startAt = 0;
    bool toggleRegistered = false;
    bool modeRegistered = false;
    AppStatus status = AppStatus::Ready;
    unsigned long captureError = 0;

    explicit App(HINSTANCE module) : instance(module) {
        options.mode = static_cast<Mode>(std::min(Preference(L"Mode", 0), 2ul));
        options.detectBorders = Preference(L"DetectBorders", 1) != 0;
        options.upscale = Preference(L"Upscale", 1) != 0;
        if (Preference(L"Language", 0) == 1) language = Language::English;
    }

    void CreateControls() {
        dpi = GetDpiForWindow(window);
        for (unsigned index = 0; index < buttons.size(); ++index) {
            const auto id = FillMode + index;
            const DWORD groupStart = id == FillMode || id == Detect || id == Start || id == Russian ? WS_GROUP : 0;
            buttons[index] = CreateWindowExW(0, L"BUTTON", nullptr,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | groupStart,
                0, 0, 0, 0, window,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        }
        PositionControls();
        toggleRegistered = RegisterHotKey(window, ToggleHotkey, HotkeyModifiers, 'U') != FALSE;
        modeRegistered = RegisterHotKey(window, ModeHotkey, HotkeyModifiers, 'M') != FALSE;
        if (!toggleRegistered) SetStatus(AppStatus::ShortcutBusy);
        const BOOL dark = TRUE;
        DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    }

    void PositionControls() {
        for (unsigned i = 0; i < buttons.size(); ++i) {
            const auto b = Controls[i];
            SetWindowPos(buttons[i], nullptr, MulDiv(b.x, dpi, 96), MulDiv(b.y, dpi, 96),
                MulDiv(b.w, dpi, 96), MulDiv(b.h, dpi, 96), SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }

    void SetStatus(AppStatus message) {
        status = message;
        InvalidateRect(window, nullptr, FALSE);
    }

    void SetControlName(ControlId id, const wchar_t* title, const wchar_t* state = nullptr) {
        std::wstring name = title;
        if (state) name += std::wstring(L" · ") + state;
        SetWindowTextW(buttons[id - FillMode], name.c_str());
    }

    void RefreshControls() {
        const auto& text = TextFor(language);
        SetControlName(Detect, text.detectBorders, options.detectBorders ? text.on : text.off);
        SetControlName(Upscale, text.upscale, options.upscale ? text.on : text.off);
        for (unsigned i = 0; i < 3; ++i) {
            SetControlName(static_cast<ControlId>(FillMode + i), text.modes[i],
                i == static_cast<unsigned>(options.mode) ? text.selected : nullptr);
        }
        SetControlName(Start, capture ? text.stop : text.start);
        SetControlName(Russian, L"Русский", language == Language::Russian ? RussianText.selected : nullptr);
        SetControlName(English, L"English", language == Language::English ? EnglishText.selected : nullptr);
        for (auto button : buttons) InvalidateRect(button, nullptr, FALSE);
        InvalidateRect(window, nullptr, FALSE);
    }

    void Stop(AppStatus message) {
        startAt = 0;
        capture.reset();
        KillTimer(window, WorkTimer);
        SetStatus(message);
        RefreshControls();
    }

    void StartCapture() {
        startAt = 0;
        auto source = GetForegroundWindow();
        if (source == window || !FullScreenRect(source, targetMonitor)) {
            KillTimer(window, WorkTimer);
            SetStatus(AppStatus::NeedFullscreen);
            FlashWindow(window, TRUE);
            return;
        }
        try {
            capture = std::make_unique<Capture>(instance, source, targetMonitor);
            nextWindowCheck = 0;
            SetTimer(window, WorkTimer, 12, nullptr);
            SetStatus(AppStatus::Active);
            RefreshControls();
        } catch (const winrt::hresult_error& error) {
            HandleError(error);
        }
    }

    void HandleError(const winrt::hresult_error& error) {
        captureError = static_cast<unsigned long>(error.code().value);
        Stop(AppStatus::CaptureError);
        FlashWindow(window, TRUE);
    }

    void OnTimer() {
        const auto now = GetTickCount64();
        if (startAt && now >= startAt) StartCapture();
        if (!capture) return;
        if (now >= nextWindowCheck) {
            RECT current{};
            if (GetForegroundWindow() != capture->Source() ||
                !FullScreenRect(capture->Source(), current) || !EqualRect(&current, &targetMonitor)) {
                Stop(AppStatus::WindowChanged);
                return;
            }
            nextWindowCheck = now + 90;
        }
        try {
            capture->Tick(options);
        } catch (const winrt::hresult_error& error) {
            HandleError(error);
        }
    }

    void SelectMode(Mode mode) {
        options.mode = mode;
        SetPreference(L"Mode", static_cast<DWORD>(mode));
        RefreshControls();
    }

    void OnCommand(int id) {
        if (id >= FillMode && id <= StretchMode) {
            SelectMode(static_cast<Mode>(id - FillMode));
        } else if (id == Detect) {
            options.detectBorders = !options.detectBorders;
            SetPreference(L"DetectBorders", options.detectBorders);
        } else if (id == Upscale) {
            options.upscale = !options.upscale;
            SetPreference(L"Upscale", options.upscale);
        } else if (id == Start) {
            if (capture || startAt) {
                Stop(AppStatus::Disabled);
            } else {
                startAt = GetTickCount64() + 4000;
                SetTimer(window, WorkTimer, 100, nullptr);
                SetStatus(AppStatus::Countdown);
                ShowWindow(window, SW_MINIMIZE);
            }
        } else if (id == Russian || id == English) {
            language = id == English ? Language::English : Language::Russian;
            SetPreference(L"Language", static_cast<DWORD>(language));
        }
        RefreshControls();
    }

    void Paint(HDC dc) {
        const auto& text = TextFor(language);
        Graphics g(dc);
        g.Clear(Background);
        g.ScaleTransform(dpi / 96.0f, dpi / 96.0f);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        Logo(g);
        Label(g, L"WideScreen 21", {88, 22, 290, 46}, 30, Primary, true);

        MONITORINFO info{sizeof(info)};
        if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info)) {
            const auto resolution = std::to_wstring(info.rcMonitor.right - info.rcMonitor.left) + L" × " +
                std::to_wstring(info.rcMonitor.bottom - info.rcMonitor.top);
            RoundedRect(g, {668, 32, 168, 34}, 8, Surface, Border);
            Dot(g, 686, 49, 3, Accent);
            Label(g, resolution.c_str(), {698, 32, 126, 34}, 14, Primary);
        }

        Stroke(g, 26, 87, 836, 87, Border);
        Label(g, text.subtitle, {26, 99, 810, 30}, 18, Muted);
        DrawPreview(g, options.mode, text);
        Label(g, text.pictureMode, {533, 149, 303, 29}, 18, Primary, true);
        Stroke(g, 533, 343, 836, 343, Border);
        Stroke(g, 26, 448, 836, 448, Border);
        Label(g, text.instructions, {255, 455, 581, 26},
            15, Primary);

        if (toggleRegistered) {
            Key(g, 255, 487, 37, L"Ctrl");
            Key(g, 297, 487, 34, L"Alt");
            Key(g, 336, 487, 25, L"U");
            Label(g, text.toggleHelp, {370, 486, 91, 26}, 13.5f, Muted);
        }
        if (modeRegistered) {
            Key(g, 479, 487, 37, L"Ctrl");
            Key(g, 521, 487, 34, L"Alt");
            Key(g, 560, 487, 25, L"M");
            Label(g, text.modeHelp, {594, 486, 195, 26}, 13.5f, Muted);
        }

        const bool warning = status == AppStatus::ShortcutBusy || status == AppStatus::NeedFullscreen ||
            status == AppStatus::CaptureError;
        std::wstring message = text.statuses[static_cast<std::size_t>(status)];
        if (status == AppStatus::CaptureError) {
            wchar_t code[16]{};
            swprintf_s(code, L"0x%08lX", captureError);
            message += std::wstring(L" · ") + code;
        }
        RoundedRect(g, {26, 542, 810, 38}, 9, Panel, Border);
        Dot(g, 46, 561, 4, warning ? Warning : Accent);
        Label(g, message.c_str(), {61, 542, 748, 38}, 13.5f, warning ? Warning : Muted);
    }

    void DrawButton(const DRAWITEMSTRUCT& item) {
        const auto& text = TextFor(language);
        const int index = static_cast<int>(item.CtlID) - FillMode;
        const auto b = Controls[index];
        Graphics g(item.hDC);
        g.Clear(Background);
        g.ScaleTransform(dpi / 96.0f, dpi / 96.0f);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        const bool pressed = item.itemState & ODS_SELECTED;
        const bool focused = item.itemState & ODS_FOCUS;
        const Box card{1, 1, b.w - 2, b.h - 2};
        if (index < 3) {
            const bool active = index == static_cast<int>(options.mode);
            RoundedRect(g, card, 8, active ? Color(0xff1f3437) : pressed ? Surface : Panel,
                focused || active ? Color(0xff70c5b6) : Border);
            SolidBrush fill(active ? Accent : Panel);
            Pen outline(active ? Accent : Muted, 1.0f);
            g.FillEllipse(&fill, 13, 16, 13, 13);
            g.DrawEllipse(&outline, 13, 16, 13, 13);
            if (active) Dot(g, 19.5f, 22.5f, 2.8f, AccentInk);
            Label(g, text.modes[index], {37, 4, 254, 19}, 14.5f, Primary, true);
            Label(g, text.modeDetails[index], {37, 22, 254, 17}, 11.5f, Muted);
        } else if (item.CtlID == Detect || item.CtlID == Upscale) {
            const bool active = item.CtlID == Detect ? options.detectBorders : options.upscale;
            RoundedRect(g, card, 8, pressed ? Surface : Panel, focused ? Accent : Border);
            Label(g, item.CtlID == Detect ? text.detectBorders : text.upscale,
                {13, 1, 243, 38}, 14, Primary);
            RoundedRect(g, {254, 10, 34, 19}, 9, active ? Accent : Border);
            Dot(g, active ? 278.0f : 264.0f, 19.5f, 6.0f, active ? AccentInk : Muted);
        } else if (item.CtlID == Start) {
            RoundedRect(g, card, 10, pressed ? Color(0xff60c6b0) : Accent,
                focused ? Primary : Color(0));
            const PointF points[] = {{16, 20}, {16, 33}, {26, 26.5f}};
            SolidBrush play(AccentInk);
            g.FillPolygon(&play, points, ARRAYSIZE(points));
            Label(g, capture ? text.stop : text.start,
                {35, 0, 161, 53}, 16, AccentInk, true);
        } else {
            const bool english = item.CtlID == English;
            const bool active = english == (language == Language::English);
            RoundedRect(g, card, 8, active ? Color(0xff1f3437) : pressed ? Surface : Panel,
                focused || active ? Color(0xff70c5b6) : Border);
            Label(g, english ? L"EN" : L"RU", {0, 0, 46, 32}, 13,
                active ? Accent : Muted, true, StringAlignmentCenter);
        }
    }
};

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto info = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        const auto app = static_cast<App*>(info->lpCreateParams);
        app->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    const auto app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!app) return DefWindowProcW(window, message, wParam, lParam);

    switch (message) {
    case WM_CREATE:
        app->CreateControls();
        app->RefreshControls();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const auto target = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        const auto offscreen = CreateCompatibleDC(target);
        const auto bitmap = CreateCompatibleBitmap(target, client.right, client.bottom);
        const auto previous = SelectObject(offscreen, bitmap);
        app->Paint(offscreen);
        BitBlt(target, 0, 0, client.right, client.bottom, offscreen, 0, 0, SRCCOPY);
        SelectObject(offscreen, previous);
        DeleteObject(bitmap);
        DeleteDC(offscreen);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DRAWITEM:
        app->DrawButton(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
        return TRUE;
    case WM_COMMAND:
        if (HIWORD(wParam) == BN_CLICKED) app->OnCommand(LOWORD(wParam));
        return 0;
    case WM_HOTKEY:
        if (wParam == ToggleHotkey) {
            if (app->capture) app->Stop(AppStatus::Disabled);
            else app->StartCapture();
        } else if (wParam == ModeHotkey) {
            app->SelectMode(static_cast<Mode>((static_cast<int>(app->options.mode) + 1) % 3));
        }
        return 0;
    case WM_TIMER:
        if (wParam == WorkTimer) app->OnTimer();
        return 0;
    case WM_DPICHANGED: {
        app->dpi = HIWORD(wParam);
        const auto rect = reinterpret_cast<const RECT*>(lParam);
        const auto size = WindowBounds(app->dpi);
        SetWindowPos(window, nullptr, rect->left, rect->top, size.right - size.left, size.bottom - size.top,
            SWP_NOZORDER | SWP_NOACTIVATE);
        app->PositionControls();
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case WM_DESTROY:
        app->capture.reset();
        UnregisterHotKey(window, ToggleHotkey);
        UnregisterHotKey(window, ModeHotkey);
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    if (const auto existing = FindWindowW(AppClass, nullptr)) {
        ShowWindow(existing, SW_RESTORE);
        SetForegroundWindow(existing);
        return 0;
    }
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    GdiplusStartupInput graphicsInput;
    ULONG_PTR graphicsToken = 0;
    if (GdiplusStartup(&graphicsToken, &graphicsInput, nullptr) != Ok) return 1;
    App app(instance);

    WNDCLASSEXW windowClass{sizeof(windowClass)};
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IconResource));
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = AppClass;
    RegisterClassExW(&windowClass);

    const auto size = WindowBounds(GetDpiForSystem());
    const auto window = CreateWindowExW(0, AppClass, L"WideScreen 21",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, size.right - size.left, size.bottom - size.top,
        nullptr, nullptr, instance, &app);
    if (!window) {
        GdiplusShutdown(graphicsToken);
        return 1;
    }
    ShowWindow(window, show);

    MSG event{};
    while (GetMessageW(&event, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &event)) {
            TranslateMessage(&event);
            DispatchMessageW(&event);
        }
    }
    GdiplusShutdown(graphicsToken);
    return static_cast<int>(event.wParam);
}
