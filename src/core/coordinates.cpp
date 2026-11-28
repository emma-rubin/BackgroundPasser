#include "core/coordinates.h"

#include <algorithm>
#include <limits>
#include <tuple>

namespace bp::core {

Rect ComputeVirtualDesktopBounds(const std::vector<MonitorDescriptor>& monitors) noexcept {
    if (monitors.empty()) {
        return Rect{};
    }

    int minX = std::numeric_limits<int>::max();
    int minY = std::numeric_limits<int>::max();
    int maxX = std::numeric_limits<int>::min();
    int maxY = std::numeric_limits<int>::min();

    bool foundValid = false;
    for (const auto& mon : monitors) {
        if (mon.screenBounds.IsEmpty()) {
            continue;
        }
        foundValid = true;
        minX = std::min(minX, mon.screenBounds.Left());
        minY = std::min(minY, mon.screenBounds.Top());
        maxX = std::max(maxX, mon.screenBounds.Right());
        maxY = std::max(maxY, mon.screenBounds.Bottom());
    }

    if (!foundValid) {
        return Rect{};
    }

    return Rect{minX, minY, maxX - minX, maxY - minY};
}

Rect MapScreenToParent(const Rect& screenRect, Point parentScreenOrigin) noexcept {
    return Rect{
        screenRect.x - parentScreenOrigin.x,
        screenRect.y - parentScreenOrigin.y,
        screenRect.width,
        screenRect.height,
    };
}

Rect MapScreenToParent(
    const Rect& screenRect,
    const Rect& parentScreenRect,
    bool parentIsRtl) noexcept {
    const int localX = parentIsRtl
        ? (parentScreenRect.Right() - screenRect.Right())
        : (screenRect.x - parentScreenRect.x);
    const int localY = screenRect.y - parentScreenRect.y;

    return Rect{
        localX,
        localY,
        screenRect.width,
        screenRect.height,
    };
}

std::vector<MonitorDescriptor> SortMonitorsForDisplay(std::vector<MonitorDescriptor> monitors) {
    std::stable_sort(
        monitors.begin(),
        monitors.end(),
        [](const MonitorDescriptor& a, const MonitorDescriptor& b) {
            return std::tuple{
                       !a.isPrimary,
                       a.screenBounds.x,
                       a.screenBounds.y,
                       a.deviceName} <
                   std::tuple{
                       !b.isPrimary,
                       b.screenBounds.x,
                       b.screenBounds.y,
                       b.deviceName};
        });
    return monitors;
}

} // namespace bp::core
