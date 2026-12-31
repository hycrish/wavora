<div align="center">

<img src="docs/banner.png" width="900" alt="Wavora wallpaper engine">

### Live and static wallpapers for Windows. Clean, simple and yours.

![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-1a1718?style=for-the-badge)
![C++20](https://img.shields.io/badge/C%2B%2B-20-c0646a?style=for-the-badge)
![WebView2](https://img.shields.io/badge/UI-WebView2-1a1718?style=for-the-badge)
![License](https://img.shields.io/badge/Code-MIT-c0646a?style=for-the-badge)

[**Download the latest release**](../../releases/latest) · [Report a bug](../../issues)

<img src="docs/screenshot.png" width="900" alt="Wavora library with preview panel and wallpaper grid">

</div>

## Features

| | |
|---|---|
| **Live wallpapers** | MP4, WebM and GIF, playing behind your desktop icons |
| **Static wallpapers** | JPG, PNG and BMP through the Windows wallpaper API |
| **Your library** | Add files or whole folders, rename and remove them |
| **Browse fast** | Static and live sections, search, filters and adjustable card size |
| **Stays out of the way** | Lives in the tray and pauses video during fullscreen apps |
| **Comes back** | Restores after sleep, with optional start with Windows |

## Install

1. Download `Wavora-windows.zip` from [Releases](../../releases/latest).
2. Extract the whole folder. Keep `ui` and `wallpapers` next to `Wavora.exe`.
3. Run `Wavora.exe`, pick a wallpaper and press **Apply wallpaper**.

Needs the [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/), which most Windows 10 and 11 PCs already have.

> [!NOTE]
> The build is not code-signed yet, so SmartScreen may warn you and Smart App Control may block it.

## Using it

- **Add your own:** *Add file* or *Add folder*. Wavora keeps a copy, so your originals are never changed.
- **Run at startup:** right-click the tray icon and tick **Start with Windows**.
- **Quit:** closing the window only hides it. Quit from the tray icon.

## Build from source

You need Visual Studio C++ Build Tools and CMake 3.21 or newer.

```bat
git clone <this-repo-url> Wavora
cd Wavora
cmake -B build
cmake --build build --config Release
build\Release\Wavora.exe
```

## Project layout

```text
src/          engine, desktop integration and tray (C++ / Win32)
ui/           interface and wallpaper player (HTML, CSS, JavaScript)
wallpapers/   bundled wallpapers: static/ and live/, subfolders are categories
docs/         README images
```

## Known limits

- Live wallpapers rely on an undocumented Explorer window layout, which a Windows update can break.
- Pause does not stop GIFs.
- Other wallpaper apps running at the same time can cover Wavora.

## License

The **source code** is [MIT](LICENSE). Wallpapers and artwork, including what appears in screenshots, are not covered by it and belong to their owners.
