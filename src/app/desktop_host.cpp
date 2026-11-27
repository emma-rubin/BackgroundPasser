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

DesktopHost FinalizeHost(HWND parentHwnd, HWND insertAfterHwnd) {
    DesktopHost host{};
    host.parentHwnd = parentHwnd;
    host.insertAfterHwnd = insertAfterHwnd;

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

    WorkerWSearchContext ctx{};
    EnumWindows(EnumTopLevelWindowsForDefView, reinterpret_cast<LPARAM>(&ctx));

    // Windows 10 and Windows 11 <= 23H2: top-level WorkerW sibling behind SHELLDLL_DefView's host.
    if (ctx.topLevelWorkerW != nullptr) {
        return FinalizeHost(ctx.topLevelWorkerW, HWND_TOP);
    }

    // Windows 11 24H2+: SHELLDLL_DefView and WorkerW are direct children of Progman.
    HWND childWorkerW = FindWindowExW(progman, ctx.defView, L"WorkerW", nullptr);
    if (childWorkerW == nullptr) {
        SendMessageTimeoutW(
            progman,
            kSpawnWorkerWMessage,
            0,
            0,
            SMTO_NORMAL,
            1000,
            &result);
        childWorkerW = FindWindowExW(progman, ctx.defView, L"WorkerW", nullptr);
        if (childWorkerW == nullptr) {
            childWorkerW = FindWindowExW(progman, nullptr, L"WorkerW", nullptr);
        }
    }

    if (childWorkerW != nullptr) {
        return FinalizeHost(childWorkerW, HWND_TOP);
    }

    // Defensive fallback: if SHELLDLL_DefView was located inside Progman without a separate
    // child WorkerW, parent directly to Progman right behind SHELLDLL_DefView.
    if (ctx.defViewHost != nullptr && ctx.defView != nullptr) {
        return FinalizeHost(ctx.defViewHost, ctx.defView);
    }

    return FinalizeHost(progman, HWND_BOTTOM);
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
