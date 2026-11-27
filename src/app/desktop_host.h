#pragma once

#include "core/coordinates.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <vector>

namespace bp::app {

struct DesktopHost {
    HWND parentHwnd = nullptr;
    HWND insertAfterHwnd = HWND_TOP;
    bool useLayeredChild = false;
    bp::core::Point clientOrigin{0, 0};

    [[nodiscard]] bool IsValid() const noexcept {
        return parentHwnd != nullptr && IsWindow(parentHwnd) != FALSE;
    }
};

[[nodiscard]] DesktopHost FindDesktopHost();
void RefreshDesktopHost(HWND hostHwnd);
[[nodiscard]] std::vector<bp::core::MonitorDescriptor> EnumerateMonitors();

} // namespace bp::app
