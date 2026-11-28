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

BOOL CALLBACK FindLastChildProc(HWND hwnd, LPARAM lParam) {
    auto* lastChild = reinterpret_cast<HWND*>(lParam);
    *lastChild = hwnd;
    return TRUE;
}

DesktopHost FinalizeHost(
    HWND parentHwnd,
    HWND insertAfterHwnd,
    HWND childWorkerW,
    bool useLayeredChild) {
    DesktopHost host{};
    host.parentHwnd = parentHwnd;
    host.insertAfterHwnd = insertAfterHwnd;
    host.childWorkerW = childWorkerW;
    host.useLayeredChild = useLayeredChild;

    if (parentHwnd != nullptr && IsWindow(parentHwnd) != FALSE) {
        const LONG_PTR parentExStyle = GetWindowLongPtrW(parentHwnd, GWL_EXSTYLE);
        host.isRtlParent = (parentExStyle & WS_EX_LAYOUTRTL) != 0;

        RECT rc{};
        if (GetWindowRect(parentHwnd, &rc) != FALSE) {
            host.parentScreenRect = bp::core::Rect{
                rc.left,
                rc.top,
                rc.right - rc.left,
                rc.bottom - rc.top,
            };
        } else {
            POINT origin{0, 0};
            if (ClientToScreen(parentHwnd, &origin) != FALSE) {
                host.parentScreenRect = bp::core::Rect{origin.x, origin.y, 0, 0};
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
    // On Win11 24H2+, Progman has WS_EX_NOREDIRECTIONBITMAP and keeps SHELLDLL_DefView +
    // child WorkerW as direct children.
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
            progmanChildWorkerW = FindWindowExW(progman, nullptr, L"WorkerW", nullptr);
        }
        // Sandwich layered WS_CHILD overlay directly underneath SHELLDLL_DefView inside Progman
        // and above the child WorkerW wallpaper window.
        return FinalizeHost(progman, progmanDefView, progmanChildWorkerW, true);
    }

    // Classic Windows 10 and Windows 11 <= 23H2:
    // Explorer moves SHELLDLL_DefView into a top-level WorkerW and spawns a sibling top-level
    // WorkerW behind it for the wallpaper.
    WorkerWSearchContext ctx{};
    EnumWindows(EnumTopLevelWindowsForDefView, reinterpret_cast<LPARAM>(&ctx));

    if (ctx.topLevelWorkerW != nullptr && ctx.defViewHost != progman) {
        return FinalizeHost(ctx.topLevelWorkerW, HWND_TOP, nullptr, false);
    }

    if (ctx.defView != nullptr && ctx.defViewHost != nullptr) {
        HWND siblingWorkerW = FindWindowExW(ctx.defViewHost, nullptr, L"WorkerW", nullptr);
        return FinalizeHost(ctx.defViewHost, ctx.defView, siblingWorkerW, true);
    }

    if (ctx.topLevelWorkerW != nullptr) {
        return FinalizeHost(ctx.topLevelWorkerW, HWND_TOP, nullptr, false);
    }

    return FinalizeHost(progman, HWND_BOTTOM, nullptr, true);
}

void EnsureWorkerWAtBottom(const DesktopHost& host) {
    if (!host.useLayeredChild ||
        host.parentHwnd == nullptr ||
        host.childWorkerW == nullptr ||
        IsWindow(host.parentHwnd) == FALSE ||
        IsWindow(host.childWorkerW) == FALSE) {
        return;
    }

    HWND lastChild = nullptr;
    EnumChildWindows(host.parentHwnd, FindLastChildProc, reinterpret_cast<LPARAM>(&lastChild));
    if (lastChild != host.childWorkerW) {
        SetWindowPos(
            host.childWorkerW,
            HWND_BOTTOM,
            0,
            0,
            0,
            0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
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
