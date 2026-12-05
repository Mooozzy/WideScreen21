# WideScreen 21

A portable Windows utility that adapts fullscreen video to ultrawide displays. It works on the picture from the active fullscreen window, so you can keep watching in your browser or video player.

[Download WideScreen21.exe for Windows x64](https://github.com/Mooozzy/WideScreen21/releases/latest/download/WideScreen21.exe) · [По-русски](#как-пользоваться)

## Quick start

1. Run `WideScreen21.exe`.
2. Open your video in fullscreen.
3. Press **Ctrl+Alt+U** to toggle processing. Press **Ctrl+Alt+M** to cycle through the display modes.

| Mode | What it does |
| --- | --- |
| Fill screen | Fills the display while keeping the original proportions, cropping the excess. |
| Blurred edges | Keeps the full frame and fills the remaining space with a blurred background. |
| Stretch | Fits the whole frame to the display by changing its proportions. |

Automatic black-bar detection and GPU upscaling with sharpening are on by default. **RU / EN** switches the interface language and saves your choice.

Requires Windows 10 version 2004 or later, or Windows 11, on x64 with a Direct3D 11-capable GPU. Fullscreen browser playback was tested in Chrome on Windows 11 at 3440×1440. Protected playback may be unavailable to Windows window capture.

## Build from source

Install Visual Studio 2022 or Build Tools with **Desktop development with C++** and the Windows SDK. Run the build script from PowerShell in the repository folder.

```powershell
.\build.ps1
```

The script places `WideScreen21.exe` in the repository root.

## Как пользоваться

[Скачать WideScreen21.exe для Windows x64](https://github.com/Mooozzy/WideScreen21/releases/latest/download/WideScreen21.exe)

1. Запустите `WideScreen21.exe` и откройте видео на весь экран в браузере или плеере.
2. Нажмите **Ctrl+Alt+U**, чтобы включить или выключить обработку.
3. Нажмите **Ctrl+Alt+M**, чтобы переключить режим изображения.

**Заполнить экран** сохраняет пропорции и обрезает края. **Мягкие края** сохраняет весь кадр и заполняет свободное место размытым фоном. **Растянуть** подгоняет весь кадр под экран с изменением пропорций.

Автопоиск чёрных полос, апскейл на видеокарте и усиление чёткости включены по умолчанию. Язык интерфейса меняется кнопками **RU / EN**.
