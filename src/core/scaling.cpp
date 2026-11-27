#include "core/scaling.h"

#include <algorithm>
#include <cmath>
#include <cwctype>

namespace bp::core {

namespace {

int FloorDiv2(int value) noexcept {
    if (value >= 0) {
        return value / 2;
    }
    return -((-value + 1) / 2);
}

std::wstring ToLowerAscii(std::wstring_view input) {
    std::wstring result;
    result.reserve(input.size());
    for (wchar_t ch : input) {
        if (ch >= L'A' && ch <= L'Z') {
            result.push_back(static_cast<wchar_t>(ch - L'A' + L'a'));
        } else {
            result.push_back(ch);
        }
    }
    return result;
}

std::wstring_view TrimWhitespace(std::wstring_view input) noexcept {
    while (!input.empty() && std::iswspace(input.front())) {
        input.remove_prefix(1);
    }
    while (!input.empty() && std::iswspace(input.back())) {
        input.remove_suffix(1);
    }
    return input;
}

} // namespace

std::wstring_view ScalingModeToString(ScalingMode mode) noexcept {
    switch (mode) {
    case ScalingMode::Fill:
        return L"Fill";
    case ScalingMode::Fit:
        return L"Fit";
    case ScalingMode::Stretch:
        return L"Stretch";
    case ScalingMode::Tile:
        return L"Tile";
    case ScalingMode::Center:
        return L"Center";
    }
    return L"Fill";
}

std::optional<ScalingMode> ParseScalingMode(std::wstring_view text) noexcept {
    const std::wstring normalized = ToLowerAscii(TrimWhitespace(text));
    if (normalized == L"fill") {
        return ScalingMode::Fill;
    }
    if (normalized == L"fit") {
        return ScalingMode::Fit;
    }
    if (normalized == L"stretch") {
        return ScalingMode::Stretch;
    }
    if (normalized == L"tile") {
        return ScalingMode::Tile;
    }
    if (normalized == L"center") {
        return ScalingMode::Center;
    }
    return std::nullopt;
}

RenderPlan ComputeRenderPlan(Size imageSize, Size monitorSize, ScalingMode mode) {
    RenderPlan plan{};
    if (!imageSize.IsValid() || !monitorSize.IsValid()) {
        plan.needsBackgroundClear = true;
        return plan;
    }

    const Rect fullSource{0, 0, imageSize.width, imageSize.height};

    switch (mode) {
    case ScalingMode::Fill: {
        const double scaleX =
            static_cast<double>(monitorSize.width) / static_cast<double>(imageSize.width);
        const double scaleY =
            static_cast<double>(monitorSize.height) / static_cast<double>(imageSize.height);
        const double scale = std::max(scaleX, scaleY);

        const int scaledW = std::max(
            monitorSize.width,
            static_cast<int>(std::ceil(static_cast<double>(imageSize.width) * scale)));
        const int scaledH = std::max(
            monitorSize.height,
            static_cast<int>(std::ceil(static_cast<double>(imageSize.height) * scale)));

        const int offsetX = FloorDiv2(monitorSize.width - scaledW);
        const int offsetY = FloorDiv2(monitorSize.height - scaledH);

        plan.needsBackgroundClear = false;
        plan.commands.push_back(DrawCommand{
            fullSource,
            Rect{offsetX, offsetY, scaledW, scaledH},
        });
        break;
    }

    case ScalingMode::Fit: {
        const double scaleX =
            static_cast<double>(monitorSize.width) / static_cast<double>(imageSize.width);
        const double scaleY =
            static_cast<double>(monitorSize.height) / static_cast<double>(imageSize.height);
        const double scale = std::min(scaleX, scaleY);

        const int scaledW = std::clamp(
            static_cast<int>(std::lround(static_cast<double>(imageSize.width) * scale)),
            1,
            monitorSize.width);
        const int scaledH = std::clamp(
            static_cast<int>(std::lround(static_cast<double>(imageSize.height) * scale)),
            1,
            monitorSize.height);

        const int offsetX = FloorDiv2(monitorSize.width - scaledW);
        const int offsetY = FloorDiv2(monitorSize.height - scaledH);

        plan.needsBackgroundClear = (scaledW < monitorSize.width) || (scaledH < monitorSize.height);
        plan.commands.push_back(DrawCommand{
            fullSource,
            Rect{offsetX, offsetY, scaledW, scaledH},
        });
        break;
    }

    case ScalingMode::Stretch: {
        plan.needsBackgroundClear = false;
        plan.commands.push_back(DrawCommand{
            fullSource,
            Rect{0, 0, monitorSize.width, monitorSize.height},
        });
        break;
    }

    case ScalingMode::Tile: {
        plan.needsBackgroundClear = false;
        const int cols = (monitorSize.width + imageSize.width - 1) / imageSize.width;
        const int rows = (monitorSize.height + imageSize.height - 1) / imageSize.height;
        plan.commands.reserve(static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows));

        for (int y = 0; y < monitorSize.height; y += imageSize.height) {
            const int drawH = std::min(imageSize.height, monitorSize.height - y);
            for (int x = 0; x < monitorSize.width; x += imageSize.width) {
                const int drawW = std::min(imageSize.width, monitorSize.width - x);
                plan.commands.push_back(DrawCommand{
                    Rect{0, 0, drawW, drawH},
                    Rect{x, y, drawW, drawH},
                });
            }
        }
        break;
    }

    case ScalingMode::Center: {
        const int offsetX = FloorDiv2(monitorSize.width - imageSize.width);
        const int offsetY = FloorDiv2(monitorSize.height - imageSize.height);

        plan.needsBackgroundClear =
            (imageSize.width < monitorSize.width) || (imageSize.height < monitorSize.height);
        plan.commands.push_back(DrawCommand{
            fullSource,
            Rect{offsetX, offsetY, imageSize.width, imageSize.height},
        });
        break;
    }
    }

    return plan;
}

} // namespace bp::core
