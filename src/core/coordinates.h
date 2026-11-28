#pragma once

#include "core/geometry.h"

#include <string>
#include <vector>

namespace bp::core {

struct MonitorDescriptor {
    std::wstring deviceName;
    Rect screenBounds;
    bool isPrimary = false;

    bool operator==(const MonitorDescriptor&) const = default;
};

[[nodiscard]] Rect ComputeVirtualDesktopBounds(const std::vector<MonitorDescriptor>& monitors) noexcept;

[[nodiscard]] Rect MapScreenToParent(
    const Rect& screenRect,
    Point parentScreenOrigin) noexcept;

[[nodiscard]] Rect MapScreenToParent(
    const Rect& screenRect,
    const Rect& parentScreenRect,
    bool parentIsRtl) noexcept;

[[nodiscard]] std::vector<MonitorDescriptor> SortMonitorsForDisplay(
    std::vector<MonitorDescriptor> monitors);

} // namespace bp::core
