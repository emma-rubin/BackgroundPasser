#pragma once

#include "app/desktop_host.h"
#include "core/coordinates.h"
#include "core/scaling.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace bp::app {

class ImageRenderer;

class OverlayWindow {
public:
    OverlayWindow() = default;
    ~OverlayWindow();

    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    static bool RegisterWindowClass(HINSTANCE instance);

    bool Create(
        HINSTANCE instance,
        const DesktopHost& host,
        const bp::core::MonitorDescriptor& monitor,
        bool visible);

    void Destroy();
    void SetVisible(bool visible);
    void UpdateRenderedBitmap(const ImageRenderer& renderer, bp::core::ScalingMode mode);

    [[nodiscard]] const bp::core::MonitorDescriptor& Monitor() const noexcept { return monitor_; }
    [[nodiscard]] HWND Handle() const noexcept { return hwnd_; }

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
    void Paint(HDC hdc);
    void ReleaseBitmap();

    HWND hwnd_ = nullptr;
    HWND insertAfterHwnd_ = HWND_TOP;
    HBITMAP cachedBitmap_ = nullptr;
    bp::core::MonitorDescriptor monitor_{};
};

} // namespace bp::app
