#include "app/app_controller.h"

#include "app/ini_storage.h"
#include "app/startup_shortcut.h"
#include "resource.h"

#include <commdlg.h>

#include <cwchar>
#include <iterator>
#include <sstream>

namespace bp::app {

namespace {

constexpr wchar_t kControllerClassName[] = L"BackgroundPasserControllerWindowClass";
constexpr UINT kTrayCallbackMsg = WM_APP + 1;
constexpr UINT kTrayIconId = 1;
constexpr UINT_PTR kRebuildTimerId = 1;
constexpr UINT_PTR kStartupSettleTimerId = 2;
constexpr int kMaxStartupSettleAttempts = 3;

constexpr UINT kCmdSelectImage = 1001;
constexpr UINT kCmdToggleVisible = 1002;
constexpr UINT kCmdExit = 1003;
constexpr UINT kCmdToggleStartup = 1004;

// Per-monitor scaling menu command range:
// monitorIndex * 8 + static_cast<UINT>(mode) starting at kCmdMonitorModeBase.
constexpr UINT kCmdMonitorModeBase = 2000;
constexpr UINT kCmdMonitorStride = 8;

constexpr bp::core::ScalingMode kAllScalingModes[] = {
    bp::core::ScalingMode::Fill,
    bp::core::ScalingMode::Fit,
    bp::core::ScalingMode::Stretch,
    bp::core::ScalingMode::Tile,
    bp::core::ScalingMode::Center,
};

std::wstring FormatMonitorMenuLabel(
    std::size_t displayIndex,
    const bp::core::MonitorDescriptor& monitor) {
    std::wostringstream out;
    out << L"Monitor " << (displayIndex + 1)
        << L" (" << monitor.screenBounds.width << L"x" << monitor.screenBounds.height << L")";
    if (monitor.isPrimary) {
        out << L" [Primary]";
    }
    return out.str();
}

} // namespace

AppController::AppController(HINSTANCE instance)
    : instance_(instance) {}

AppController::~AppController() {
    DestroyOverlays();
    RemoveTrayIcon();
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (ownsTrayIcon_ && trayIcon_ != nullptr) {
        DestroyIcon(trayIcon_);
        trayIcon_ = nullptr;
        ownsTrayIcon_ = false;
    }
}

bool AppController::Initialize() {
    if (!OverlayWindow::RegisterWindowClass(instance_)) {
        return false;
    }

    taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");

    if (!CreateControllerWindow()) {
        return false;
    }

    trayIcon_ = static_cast<HICON>(LoadImageW(
        instance_,
        MAKEINTRESOURCEW(IDI_APP_ICON),
        IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),
        GetSystemMetrics(SM_CYSMICON),
        LR_DEFAULTCOLOR));
    if (trayIcon_ != nullptr) {
        ownsTrayIcon_ = true;
    } else {
        trayIcon_ = LoadIconW(nullptr, IDI_APPLICATION);
        ownsTrayIcon_ = false;
    }

    // At Windows login/boot, Explorer's taskbar may not be ready yet; if AddTrayIcon()
    // fails initially, keep running and retry via the startup settle timer & TaskbarCreated.
    AddTrayIcon();

    exePath_ = GetExecutablePath();
    exeDir_ = GetExecutableDirectory();
    iniPath_ = GetConfigIniPath(exeDir_);
    config_ = LoadConfigFromIni(iniPath_);

    LoadStartupImage();
    RebuildOverlays();

    // Schedule lightweight boot-settle passes (+2s, +5s, +10s) so late-initializing
    // Explorer desktop/theme startup never buries the overlay or drops the tray icon.
    startupSettleAttempts_ = 0;
    SetTimer(hwnd_, kStartupSettleTimerId, 2000, nullptr);
    return true;
}

int AppController::RunMessageLoop() {
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

bool AppController::CreateControllerWindow() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = &AppController::WindowProc;
    wc.hInstance = instance_;
    wc.lpszClassName = kControllerClassName;

    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    // Hidden top-level tool window (not HWND_MESSAGE) so it receives WM_DISPLAYCHANGE
    // and TaskbarCreated broadcasts while remaining invisible with no taskbar button.
    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kControllerClassName,
        L"Background Passer",
        WS_POPUP,
        0,
        0,
        0,
        0,
        nullptr,
        nullptr,
        instance_,
        this);

    return hwnd_ != nullptr;
}

bool AppController::AddTrayIcon() {
    if (hwnd_ == nullptr) {
        return false;
    }

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(NOTIFYICONDATAW);
    nid.hWnd = hwnd_;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = kTrayCallbackMsg;
    nid.hIcon = trayIcon_;
    wcsncpy_s(nid.szTip, L"Background Passer", _TRUNCATE);

    if (Shell_NotifyIconW(NIM_ADD, &nid) == FALSE) {
        return false;
    }

    trayIconAdded_ = true;
    return true;
}

void AppController::RemoveTrayIcon() {
    if (!trayIconAdded_ || hwnd_ == nullptr) {
        return;
    }

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(NOTIFYICONDATAW);
    nid.hWnd = hwnd_;
    nid.uID = kTrayIconId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    trayIconAdded_ = false;
}

void AppController::LoadStartupImage() {
    const auto exeFiles = ListFilesInDirectory(exeDir_);
    const std::wstring chosen = bp::core::SelectStartupImage(
        config_,
        exeFiles,
        [](const std::wstring& path) { return FileExists(path); });

    if (!chosen.empty() && renderer_.LoadFromFile(chosen)) {
        config_.imagePath = chosen;
    } else {
        renderer_.Clear();
    }
}

void AppController::RebuildOverlays() {
    const HWND previousHost = desktopHost_.parentHwnd;
    DestroyOverlays();

    desktopHost_ = FindDesktopHost();
    if (!desktopHost_.IsValid()) {
        return;
    }

    const auto monitors =
        bp::core::ApplyMonitorResolutionOverrides(EnumerateMonitors(), config_);
    const bool shouldShow = config_.visible && renderer_.HasImage();

    for (const auto& mon : monitors) {
        auto overlay = std::make_unique<OverlayWindow>();
        if (overlay->Create(instance_, desktopHost_, mon, shouldShow)) {
            const bp::core::ScalingMode mode = config_.GetMonitorMode(mon.deviceName);
            overlay->UpdateRenderedBitmap(renderer_, mode);
            overlays_.push_back(std::move(overlay));
        }
    }

    if (!shouldShow) {
        RefreshDesktopHost(desktopHost_.parentHwnd);
    }
    if (previousHost != nullptr && previousHost != desktopHost_.parentHwnd) {
        RefreshDesktopHost(previousHost);
    }
}

void AppController::DestroyOverlays() {
    overlays_.clear();
    if (desktopHost_.IsValid()) {
        RefreshDesktopHost(desktopHost_.parentHwnd);
    }
}

void AppController::ScheduleRebuild(UINT delayMs) {
    if (hwnd_ != nullptr) {
        SetTimer(hwnd_, kRebuildTimerId, delayMs, nullptr);
    }
}

void AppController::HandleStartupSettle() {
    ++startupSettleAttempts_;

    if (!trayIconAdded_) {
        AddTrayIcon();
    }

    if (config_.visible && renderer_.HasImage()) {
        const DesktopHost currentHost = FindDesktopHost();
        const bool hostChanged =
            !desktopHost_.IsValid() ||
            overlays_.empty() ||
            currentHost.parentHwnd != desktopHost_.parentHwnd ||
            currentHost.insertAfterHwnd != desktopHost_.insertAfterHwnd ||
            currentHost.childWorkerW != desktopHost_.childWorkerW ||
            currentHost.parentScreenRect != desktopHost_.parentScreenRect;

        if (hostChanged) {
            RebuildOverlays();
        } else {
            EnsureWorkerWAtBottom(desktopHost_);
            for (auto& overlay : overlays_) {
                overlay->SetVisible(true);
            }
        }
    }

    if (startupSettleAttempts_ >= kMaxStartupSettleAttempts && trayIconAdded_) {
        KillTimer(hwnd_, kStartupSettleTimerId);
        return;
    }

    if (startupSettleAttempts_ >= 15) {
        // Hard cap so the timer never runs indefinitely.
        KillTimer(hwnd_, kStartupSettleTimerId);
        return;
    }

    const UINT nextDelayMs = (startupSettleAttempts_ == 1) ? 3000u : 5000u;
    SetTimer(hwnd_, kStartupSettleTimerId, nextDelayMs, nullptr);
}

void AppController::ShowContextMenu() {
    if (isDialogOpen_ || hwnd_ == nullptr) {
        return;
    }

    HMENU rootMenu = CreatePopupMenu();
    if (rootMenu == nullptr) {
        return;
    }

    if (overlays_.empty()) {
        AppendMenuW(rootMenu, MF_STRING | MF_GRAYED, 0, L"No Monitors Detected");
    } else {
        for (std::size_t i = 0; i < overlays_.size(); ++i) {
            HMENU subMenu = CreatePopupMenu();
            if (subMenu == nullptr) {
                continue;
            }

            const auto& mon = overlays_[i]->Monitor();
            const bp::core::ScalingMode currentMode = config_.GetMonitorMode(mon.deviceName);
            const UINT firstId = kCmdMonitorModeBase + static_cast<UINT>(i) * kCmdMonitorStride;
            const UINT lastId = firstId + static_cast<UINT>(std::size(kAllScalingModes)) - 1;

            for (std::size_t m = 0; m < std::size(kAllScalingModes); ++m) {
                const auto mode = kAllScalingModes[m];
                const std::wstring modeLabel(bp::core::ScalingModeToString(mode));
                AppendMenuW(
                    subMenu,
                    MF_STRING,
                    firstId + static_cast<UINT>(m),
                    modeLabel.c_str());
            }

            const UINT checkedId = firstId + static_cast<UINT>(currentMode);
            CheckMenuRadioItem(subMenu, firstId, lastId, checkedId, MF_BYCOMMAND);

            const std::wstring monLabel = FormatMonitorMenuLabel(i, mon);
            AppendMenuW(
                rootMenu,
                MF_POPUP,
                reinterpret_cast<UINT_PTR>(subMenu),
                monLabel.c_str());
        }
    }

    AppendMenuW(rootMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(rootMenu, MF_STRING, kCmdSelectImage, L"Select Image...");
    AppendMenuW(
        rootMenu,
        MF_STRING,
        kCmdToggleVisible,
        config_.visible ? L"Hide Overlay" : L"Show Overlay");
    AppendMenuW(
        rootMenu,
        MF_STRING | (IsStartupEnabled() ? MF_CHECKED : MF_UNCHECKED),
        kCmdToggleStartup,
        L"Start with Windows");
    AppendMenuW(rootMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(rootMenu, MF_STRING, kCmdExit, L"Exit");

    POINT cursorPos{};
    GetCursorPos(&cursorPos);

    // Required by TrackPopupMenu documentation so clicking outside dismisses the menu.
    SetForegroundWindow(hwnd_);
    const UINT selected = static_cast<UINT>(TrackPopupMenu(
        rootMenu,
        TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
        cursorPos.x,
        cursorPos.y,
        0,
        hwnd_,
        nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);

    DestroyMenu(rootMenu);

    if (selected != 0) {
        HandleMenuCommand(selected);
    }
}

void AppController::HandleMenuCommand(UINT commandId) {
    if (commandId == kCmdSelectImage) {
        PromptSelectImage();
        return;
    }
    if (commandId == kCmdToggleVisible) {
        ToggleVisibility();
        return;
    }
    if (commandId == kCmdToggleStartup) {
        ToggleStartup();
        return;
    }
    if (commandId == kCmdExit) {
        DestroyOverlays();
        RemoveTrayIcon();
        PostQuitMessage(0);
        return;
    }

    if (commandId >= kCmdMonitorModeBase) {
        const UINT offset = commandId - kCmdMonitorModeBase;
        const std::size_t monitorIndex = static_cast<std::size_t>(offset / kCmdMonitorStride);
        const UINT modeIndex = offset % kCmdMonitorStride;
        if (monitorIndex < overlays_.size() && modeIndex < std::size(kAllScalingModes)) {
            SetMonitorScalingMode(monitorIndex, kAllScalingModes[modeIndex]);
        }
    }
}

void AppController::PromptSelectImage() {
    if (isDialogOpen_) {
        return;
    }
    isDialogOpen_ = true;

    std::vector<wchar_t> fileBuffer(4096, L'\0');
    if (!config_.imagePath.empty() && config_.imagePath.size() < fileBuffer.size()) {
        wcsncpy_s(fileBuffer.data(), fileBuffer.size(), config_.imagePath.c_str(), _TRUNCATE);
    }

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter =
        L"Image Files (*.jpg;*.jpeg;*.png;*.bmp)\0*.jpg;*.jpeg;*.png;*.bmp\0"
        L"All Files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = fileBuffer.data();
    ofn.nMaxFile = static_cast<DWORD>(fileBuffer.size());
    ofn.lpstrInitialDir = exeDir_.empty() ? nullptr : exeDir_.c_str();
    ofn.lpstrTitle = L"Select Background Overlay Image";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    const BOOL chosen = GetOpenFileNameW(&ofn);
    isDialogOpen_ = false;

    if (chosen == FALSE) {
        return;
    }

    const std::wstring selectedPath(fileBuffer.data());
    if (!bp::core::IsSupportedImageExtension(selectedPath)) {
        MessageBoxW(
            hwnd_,
            L"Please select a supported image file (.jpg, .jpeg, .png, or .bmp).",
            L"Background Passer",
            MB_OK | MB_ICONWARNING);
        return;
    }

    if (!renderer_.LoadFromFile(selectedPath)) {
        MessageBoxW(
            hwnd_,
            L"Unable to load the selected image file.",
            L"Background Passer",
            MB_OK | MB_ICONERROR);
        return;
    }

    config_.imagePath = selectedPath;
    config_.visible = true;
    SaveConfigToIni(iniPath_, config_);

    if (overlays_.empty()) {
        RebuildOverlays();
    } else {
        for (auto& overlay : overlays_) {
            const auto mode = config_.GetMonitorMode(overlay->Monitor().deviceName);
            overlay->UpdateRenderedBitmap(renderer_, mode);
            overlay->SetVisible(true);
        }
    }
}

void AppController::ToggleVisibility() {
    config_.visible = !config_.visible;
    SaveConfigToIni(iniPath_, config_);

    const bool shouldShow = config_.visible && renderer_.HasImage();
    for (auto& overlay : overlays_) {
        overlay->SetVisible(shouldShow);
    }

    if (!shouldShow && desktopHost_.IsValid()) {
        RefreshDesktopHost(desktopHost_.parentHwnd);
    }
}

void AppController::ToggleStartup() {
    const bool enable = !IsStartupEnabled();
    if (!SetStartupEnabled(enable, exePath_, exeDir_)) {
        MessageBoxW(
            hwnd_,
            L"Unable to update the Windows Startup folder shortcut.",
            L"Background Passer",
            MB_OK | MB_ICONWARNING);
    }
}

void AppController::SetMonitorScalingMode(
    std::size_t monitorIndex,
    bp::core::ScalingMode mode) {
    if (monitorIndex >= overlays_.size()) {
        return;
    }

    auto& overlay = overlays_[monitorIndex];
    config_.SetMonitorMode(overlay->Monitor().deviceName, mode);
    SaveConfigToIni(iniPath_, config_);
    overlay->UpdateRenderedBitmap(renderer_, mode);
}

LRESULT CALLBACK AppController::WindowProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam) {
    AppController* self = nullptr;
    if (msg == WM_NCCREATE) {
        const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<AppController*>(createStruct->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<AppController*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self != nullptr) {
        return self->HandleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT AppController::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (taskbarCreatedMsg_ != 0 && msg == taskbarCreatedMsg_) {
        trayIconAdded_ = false;
        AddTrayIcon();
        ScheduleRebuild(500);
        return 0;
    }

    switch (msg) {
    case kTrayCallbackMsg:
        if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_CONTEXTMENU) {
            ShowContextMenu();
        }
        return 0;

    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
        ScheduleRebuild(250);
        return 0;

    case WM_SETTINGCHANGE:
        if (wParam == SPI_SETDESKWALLPAPER || wParam == SPI_SETWORKAREA) {
            ScheduleRebuild(350);
        } else if (lParam != 0) {
            const std::wstring_view area(reinterpret_cast<const wchar_t*>(lParam));
            if (area == L"ImmersiveColorSet" || area == L"WindowsThemeElement") {
                ScheduleRebuild(350);
            }
        }
        return 0;

    case WM_TIMER:
        if (wParam == kRebuildTimerId) {
            KillTimer(hwnd_, kRebuildTimerId);
            RebuildOverlays();
        } else if (wParam == kStartupSettleTimerId) {
            HandleStartupSettle();
        }
        return 0;

    case WM_CLOSE:
        DestroyOverlays();
        RemoveTrayIcon();
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

} // namespace bp::app
