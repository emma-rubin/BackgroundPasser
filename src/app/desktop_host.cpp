#include "app/desktop_host.h"

namespace bp::app {

namespace {

constexpr UINT kSpawnWorkerWMessage = 0x052C;

struct WorkerWSearchContext {
    HWND defViewHost = nullptr;
    HWND defView = nullptr;
    HWND topLevelWorkerW = nullptr;
};

BOOL CALLBACK EnumTopLevelWindowsForDefView(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<WorkerWSearchContext*>(lParam);
    HWND defView = FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr);
    if (defView != nullptr) {
        ctx->defViewHost = hwnd;
        ctx->defView = defView;
        // Classic Windows 10 / Windows 11 <= 23H2 hierarchy:
        // The wallpaper WorkerW is the top-level WorkerW directly after the window
        // that owns SHELLDLL_DefView.
        ctx->topLevelWorkerW = FindWindowExW(nullptr, hwnd, L"WorkerW", nullptr);
        return FALSE;
    }
    return TRUE;
}

BOOL CALLBACK MonitorEnumCallback(HMONITOR hMonitor, HDC /*hdc*/, LPRECT /*clipRect*/, LPARAM lParam) {
    auto* monitors = reinterpret_cast<std::vector<bp::core::MonitorDescriptor>*>(lParam);

    MONITORINFOEXW info{};
    info.cbSize = sizeof(MONITORINFOEXW);
    if (GetMonitorInfoW(hMonitor, &info) != FALSE) {
        bp::core::MonitorDescriptor desc{};
        desc.deviceName = info.szDevice;
        desc.screenBounds = bp::core::Rect{
            info.rcMonitor.left,
            info.rcMonitor.top,
            info.rcMonitor.right - info.rcMonitor.left,
            info.rcMonitor.bottom - info.rcMonitor.top,
        };
        desc.isPrimary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
        monitors->push_back(std::move(desc));
    }

    return TRUE;
}

DesktopHost FinalizeHost(HWND parentHwnd, HWND insertAfterHwnd, bool useLayeredChild) {
    DesktopHost host{};
    host.parentHwnd = parentHwnd;
    host.insertAfterHwnd = insertAfterHwnd;
    host.useLayeredChild = useLayeredChild;

    if (parentHwnd != nullptr && IsWindow(parentHwnd) != FALSE) {
        POINT origin{0, 0};
        if (ClientToScreen(parentHwnd, &origin) != FALSE) {
            host.clientOrigin = bp::core::Point{origin.x, origin.y};
        } else {
            RECT rc{};
            if (GetWindowRect(parentHwnd, &rc) != FALSE) {
                host.clientOrigin = bp::core::Point{rc.left, rc.top};
            }
        }
    }

    return host;
}

} // namespace

DesktopHost FindDesktopHost() {
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (progman == nullptr) {
        return {};
    }

    // Request Explorer to spawn the WorkerW layer behind the desktop icons.
    DWORD_PTR result = 0;
    SendMessageTimeoutW(
        progman,
        kSpawnWorkerWMessage,
        0xD,
        0x1,
        SMTO_NORMAL,
        1000,
        &result);

    // Check for Windows 11 24H2+ Raised Desktop FIRST before looking at top-level WorkerWs,
    // because unrelated hidden top-level WorkerW windows can exist after Progman on Win11 24H2+.
    // On Win11 24H2+, Progman keeps SHELLDLL_DefView as a direct child AND owns a child WorkerW
    // (or has WS_EX_NOREDIRECTIONBITMAP).
    HWND progmanDefView = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);
    HWND progmanChildWorkerW = FindWindowExW(progman, nullptr, L"WorkerW", nullptr);
    const LONG_PTR progmanExStyle = GetWindowLongPtrW(progman, GWL_EXSTYLE);
    const bool isRaisedDesktop =
        (progmanDefView != nullptr) &&
        ((progmanChildWorkerW != nullptr) ||
         ((progmanExStyle & WS_EX_NOREDIRECTIONBITMAP) != 0));

    if (isRaisedDesktop) {
        if (progmanChildWorkerW == nullptr) {
            SendMessageTimeoutW(
                progman,
                kSpawnWorkerWMessage,
                0,
                0,
                SMTO_NORMAL,
                1000,
                &result);
        }
        // Sandwich layered WS_CHILD overlay directly underneath SHELLDLL_DefView inside Progman.
        return FinalizeHost(progman, progmanDefView, true);
    }

    // Classic Windows 10 and Windows 11 <= 23H2:
    // Explorer moves SHELLDLL_DefView into a top-level WorkerW and spawns a sibling top-level
    // WorkerW behind it for the wallpaper.
    WorkerWSearchContext ctx{};
    EnumWindows(EnumTopLevelWindowsForDefView, reinterpret_cast<LPARAM>(&ctx));

    if (ctx.topLevelWorkerW != nullptr && ctx.defViewHost != progman) {
        return FinalizeHost(ctx.topLevelWorkerW, HWND_TOP, false);
    }

    // Fallback: if SHELLDLL_DefView was located inside Progman without a sibling WorkerW.
    if (ctx.defView != nullptr && ctx.defViewHost != nullptr) {
        return FinalizeHost(ctx.defViewHost, ctx.defView, true);
    }

    if (ctx.topLevelWorkerW != nullptr) {
        return FinalizeHost(ctx.topLevelWorkerW, HWND_TOP, false);
    }

    return FinalizeHost(progman, HWND_BOTTOM, true);
}

void RefreshDesktopHost(HWND hostHwnd) {
    if (hostHwnd == nullptr || IsWindow(hostHwnd) == FALSE) {
        return;
    }
    InvalidateRect(hostHwnd, nullptr, TRUE);
    RedrawWindow(
        hostHwnd,
        nullptr,
        nullptr,
        RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

std::vector<bp::core::MonitorDescriptor> EnumerateMonitors() {
    std::vector<bp::core::MonitorDescriptor> monitors;
    EnumDisplayMonitors(
        nullptr,
        nullptr,
        MonitorEnumCallback,
        reinterpret_cast<LPARAM>(&monitors));
    return bp::core::SortMonitorsForDisplay(std::move(monitors));
}

} // namespace bp::app
