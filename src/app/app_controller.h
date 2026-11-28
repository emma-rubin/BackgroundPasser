#pragma once

#include "app/desktop_host.h"
#include "app/image_renderer.h"
#include "app/overlay_window.h"
#include "core/config.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include <memory>
#include <string>
#include <vector>

namespace bp::app {

class AppController {
public:
    explicit AppController(HINSTANCE instance);
    ~AppController();

    AppController(const AppController&) = delete;
    AppController& operator=(const AppController&) = delete;

    bool Initialize();
    int RunMessageLoop();

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    bool CreateControllerWindow();
    bool AddTrayIcon();
    void RemoveTrayIcon();
    void ShowContextMenu();
    void HandleMenuCommand(UINT commandId);

    void LoadStartupImage();
    void PromptSelectImage();
    void ToggleVisibility();
    void ToggleStartup();
    void SetMonitorScalingMode(std::size_t monitorIndex, bp::core::ScalingMode mode);

    void RebuildOverlays();
    void DestroyOverlays();
    void ScheduleRebuild(UINT delayMs);
    void HandleStartupSettle();

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HICON trayIcon_ = nullptr;
    bool ownsTrayIcon_ = false;
    bool trayIconAdded_ = false;
    bool isDialogOpen_ = false;
    UINT taskbarCreatedMsg_ = 0;
    int startupSettleAttempts_ = 0;

    std::wstring exePath_;
    std::wstring exeDir_;
    std::wstring iniPath_;
    bp::core::AppConfig config_{};

    DesktopHost desktopHost_{};
    ImageRenderer renderer_;
    std::vector<std::unique_ptr<OverlayWindow>> overlays_;
};

} // namespace bp::app
