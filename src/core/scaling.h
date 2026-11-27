#pragma once

#include "core/geometry.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bp::core {

enum class ScalingMode {
    Fill = 0,
    Fit = 1,
    Stretch = 2,
    Tile = 3,
    Center = 4,
};

struct DrawCommand {
    Rect sourceRect;
    Rect destRect;

    constexpr bool operator==(const DrawCommand&) const = default;
};

struct RenderPlan {
    bool needsBackgroundClear = false;
    std::vector<DrawCommand> commands;

    bool operator==(const RenderPlan&) const = default;
};

[[nodiscard]] std::wstring_view ScalingModeToString(ScalingMode mode) noexcept;
[[nodiscard]] std::optional<ScalingMode> ParseScalingMode(std::wstring_view text) noexcept;

[[nodiscard]] RenderPlan ComputeRenderPlan(
    Size imageSize,
    Size monitorSize,
    ScalingMode mode);

} // namespace bp::core
