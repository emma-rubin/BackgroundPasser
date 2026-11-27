#pragma once

#include "core/coordinates.h"
#include "core/geometry.h"
#include "core/scaling.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bp::core {

inline constexpr std::wstring_view kGeneralSection = L"General";
inline constexpr std::wstring_view kImagePathKey = L"ImagePath";
inline constexpr std::wstring_view kDefaultModeKey = L"DefaultMode";
inline constexpr std::wstring_view kVisibleKey = L"Visible";
inline constexpr std::wstring_view kMonitorsSection = L"Monitors";
inline constexpr std::wstring_view kMonitorResolutionsSection = L"MonitorResolutions";

struct AppConfig {
    std::wstring imagePath;
    ScalingMode defaultMode = ScalingMode::Fill;
    bool visible = true;
    std::map<std::wstring, ScalingMode> monitorModes;
    std::map<std::wstring, Size> monitorResolutions;

    [[nodiscard]] ScalingMode GetMonitorMode(std::wstring_view deviceName) const;
    void SetMonitorMode(std::wstring_view deviceName, ScalingMode mode);

    [[nodiscard]] std::optional<Size> GetMonitorResolutionOverride(
        std::wstring_view deviceName) const;
    void SetMonitorResolutionOverride(std::wstring_view deviceName, Size size);

    bool operator==(const AppConfig&) const = default;
};

[[nodiscard]] bool IsSupportedImageExtension(std::wstring_view path) noexcept;
[[nodiscard]] std::wstring SanitizeMonitorKey(std::wstring_view deviceName);
[[nodiscard]] std::optional<Size> ParseResolution(std::wstring_view text) noexcept;
[[nodiscard]] std::wstring FormatResolution(Size size);

[[nodiscard]] std::vector<MonitorDescriptor> ApplyMonitorResolutionOverrides(
    std::vector<MonitorDescriptor> monitors,
    const AppConfig& config);

[[nodiscard]] std::wstring SelectStartupImage(
    const AppConfig& config,
    const std::vector<std::wstring>& exeDirectoryFiles,
    const std::function<bool(const std::wstring&)>& fileExists);

[[nodiscard]] AppConfig ParseIniText(std::wstring_view iniText);
[[nodiscard]] std::wstring SerializeIniText(const AppConfig& config);

} // namespace bp::core
