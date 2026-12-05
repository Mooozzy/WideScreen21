#pragma once

#include <array>
#include <cstddef>

namespace wide {

enum class Language { Russian, English };

enum class AppStatus {
    Ready, ShortcutBusy, NeedFullscreen, Active, CaptureError, WindowChanged, Disabled, Countdown, Count
};

struct UiText {
    std::array<const wchar_t*, 3> modes;
    std::array<const wchar_t*, 3> modeDetails;
    const wchar_t* subtitle;
    const wchar_t* preview;
    const wchar_t* pictureMode;
    const wchar_t* instructions;
    const wchar_t* toggleHelp;
    const wchar_t* modeHelp;
    const wchar_t* detectBorders;
    const wchar_t* upscale;
    const wchar_t* start;
    const wchar_t* stop;
    const wchar_t* on;
    const wchar_t* off;
    const wchar_t* selected;
    std::array<const wchar_t*, static_cast<std::size_t>(AppStatus::Count)> statuses;
};

inline constexpr UiText RussianText{
    {L"Заполнить экран", L"Мягкие края", L"Растянуть"},
    {L"Исходные пропорции · обрезка краёв", L"Весь кадр · размытое продолжение", L"Весь кадр · изменённые пропорции"},
    L"Полноэкранное видео на ультрашироком мониторе",
    L"Предпросмотр", L"Режим изображения",
    L"Откройте видео на весь экран, затем включите обработку.",
    L"вкл. / выкл.", L"сменить режим",
    L"Убирать чёрные полосы", L"Апскейл и чёткость",
    L"Включить через 4 с", L"Выключить",
    L"вкл.", L"выкл.", L"выбран",
    {
        L"Готово к запуску",
        L"Ctrl + Alt + U занято. Используйте кнопку запуска.",
        L"Разверните видео на весь экран и попробуйте снова.",
        L"Полноэкранная обработка включена",
        L"Захват окна недоступен",
        L"Обработка выключена после смены окна.",
        L"Обработка выключена",
        L"Переключитесь на полноэкранное видео."
    }
};

inline constexpr UiText EnglishText{
    {L"Fill screen", L"Blurred edges", L"Stretch"},
    {L"Preserves proportions · crops edges", L"Full frame · blurred edges", L"Full frame · stretches to fit"},
    L"Fullscreen video on ultrawide monitors",
    L"Preview", L"Display mode",
    L"Make the video fullscreen, then turn on WideScreen 21.",
    L"toggle", L"switch mode",
    L"Remove black bars", L"Upscale and sharpen",
    L"Start in 4 s", L"Turn off",
    L"on", L"off", L"selected",
    {
        L"Ready",
        L"Ctrl + Alt + U is in use. Use the start button.",
        L"Make the video fullscreen and try again.",
        L"Fullscreen processing is on",
        L"Window capture is unavailable",
        L"Processing stopped after switching windows.",
        L"Processing is off",
        L"Switch to your fullscreen video."
    }
};

inline const UiText& TextFor(Language language) {
    return language == Language::English ? EnglishText : RussianText;
}

} // namespace wide
