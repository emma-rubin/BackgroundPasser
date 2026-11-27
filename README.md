# Background Passer

A lightweight, completely offline native Windows desktop utility (C++20 / Win32 / GDI+) that displays a single local image behind the desktop icons — overlaying your existing wallpaper without modifying Windows wallpaper settings or the registry.

## Features

- **Zero Registry / Settings Changes:** Uses standard Win32 `Progman` / `WorkerW` desktop layering (supporting both Windows 10 / Windows 11 ≤23H2 and Windows 11 24H2+ hierarchies). Never calls `SystemParametersInfo(SPI_SETDESKWALLPAPER)` or modifies registry keys.
- **Completely Offline & Standalone:** Zero third-party libraries, zero network calls, zero telemetry, statically linked C++ runtime (`/MT`), and no administrator privileges required (`asInvoker`).
- **Multi-Monitor & Per-Monitor DPI Aware (`PerMonitorV2`):** Accurately maps virtual desktop coordinates (including negative offsets) across monitors with mixed resolutions, orientations, and DPI scaling, and automatically rebuilds overlays on `WM_DISPLAYCHANGE`.
- **Per-Monitor Scaling Modes:** High-quality bicubic GDI+ rendering supporting **Fill**, **Fit**, **Stretch**, **Tile**, and **Center** independently per display.
- **System Tray Controls:** Runs exclusively in the hidden icons area (`Shell_NotifyIconW`) with no taskbar entry:
  - Per-monitor scaling submenus
  - **Select Image...** (`.jpg`, `.jpeg`, `.png`, `.bmp`)
  - **Show / Hide Overlay**
  - **Start with Windows** *(optional checkmark — creates/removes a shortcut in your user `shell:startup` folder with zero registry writes)*
  - **Exit** (cleanly removes tray icon, destroys overlay windows, and repaints the native wallpaper)

## Usage

1. Download `BackgroundPasser.exe` from the [Releases](../../releases) page.
2. *(Optional)* Place a `.jpg`, `.jpeg`, `.png`, or `.bmp` file in the same folder as `BackgroundPasser.exe` for automatic loading on startup.
3. Run `BackgroundPasser.exe`.
4. Right-click the **Background Passer** icon in the Windows system tray (hidden icons area) to select an image, choose per-monitor scaling modes, toggle visibility, or exit.

Preferences are stored locally in `config.ini` next to the executable.

### Optional: Manual Display Resolution Override (`config.ini`)

By default, Background Passer automatically detects each monitor's resolution from Windows. If a display occasionally reports the wrong dimensions (for example, reporting `1900x1080` instead of `1900x1200`), you can optionally override the resolution per monitor in `config.ini`:

1. Exit Background Passer from the system tray icon.
2. Open `config.ini` (in the same folder as `BackgroundPasser.exe`) in Notepad.
3. Add a `[MonitorResolutions]` section with `<MonitorKey>=<Width>x<Height>` for the display you want to override:

```ini
[MonitorResolutions]
DISPLAY1=1900x1200
```

- Monitor keys match the names under `[Monitors]` in `config.ini` (`DISPLAY1`, `DISPLAY2`, etc.).
- Any monitor not listed under `[MonitorResolutions]` continues using automatic detection.
- Save `config.ini` and launch `BackgroundPasser.exe` again. To revert to automatic detection, simply delete that line (or the `[MonitorResolutions]` section) and restart the app.

## Building from Source

### Prerequisites
- Windows 10 or Windows 11 (x64)
- CMake 3.20+
- Visual Studio 2022 or Build Tools for Visual Studio 2022 (MSVC C++20 + Windows 10/11 SDK)

### Build & Test Commands

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The standalone Release executable is produced at `build/Release/BackgroundPasser.exe`.

## Privacy & Security

- **No network access:** The binary links only `gdiplus.dll`, `user32.dll`, `gdi32.dll`, `shell32.dll`, `comdlg32.dll`, `ole32.dll`, and `kernel32.dll`.
- **No elevated privileges:** Runs strictly as `asInvoker`.
- **No registry persistence, hooks, or injection:** Optional auto-start uses only a standard shortcut in the user's own `shell:startup` folder when explicitly enabled from the tray menu.

### Code Signing Policy

Official release binaries built from this repository's GitHub Actions release workflow are intended to be code-signed via [SignPath.io](https://about.signpath.io/) with a certificate provided by the [SignPath Foundation](https://signpath.org/).

- **Team roles:** Repository maintainers act as committers, reviewers, and approvers for release signing requests.
- **Build provenance:** All release binaries are built exclusively on GitHub-hosted `windows-latest` runners directly from tagged commits in this repository.
- **Privacy:** This application does not collect, transmit, or store any user telemetry or personal data.

## License

Licensed under the [MIT License](LICENSE).
