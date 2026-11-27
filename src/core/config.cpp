#include "core/config.h"

#include <algorithm>
#include <cwctype>
#include <limits>
#include <sstream>

namespace bp::core {

namespace {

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

bool ParseBoolValue(std::wstring_view value, bool fallback) noexcept {
    const std::wstring normalized = ToLowerAscii(TrimWhitespace(value));
    if (normalized == L"1" || normalized == L"true" || normalized == L"yes") {
        return true;
    }
    if (normalized == L"0" || normalized == L"false" || normalized == L"no") {
        return false;
    }
    return fallback;
}

std::optional<int> ParsePositiveInt(std::wstring_view text) noexcept {
    text = TrimWhitespace(text);
    if (text.empty()) {
        return std::nullopt;
    }

    long long value = 0;
    for (wchar_t ch : text) {
        if (ch < L'0' || ch > L'9') {
            return std::nullopt;
        }
        value = value * 10 + (ch - L'0');
        if (value > std::numeric_limits<int>::max()) {
            return std::nullopt;
        }
    }

    if (value <= 0) {
        return std::nullopt;
    }
    return static_cast<int>(value);
}

} // namespace

ScalingMode AppConfig::GetMonitorMode(std::wstring_view deviceName) const {
    const std::wstring key = SanitizeMonitorKey(deviceName);
    const auto it = monitorModes.find(key);
    if (it != monitorModes.end()) {
        return it->second;
    }
    return defaultMode;
}

void AppConfig::SetMonitorMode(std::wstring_view deviceName, ScalingMode mode) {
    const std::wstring key = SanitizeMonitorKey(deviceName);
    if (!key.empty()) {
        monitorModes[key] = mode;
    }
}

std::optional<Size> AppConfig::GetMonitorResolutionOverride(
    std::wstring_view deviceName) const {
    const std::wstring key = SanitizeMonitorKey(deviceName);
    const auto it = monitorResolutions.find(key);
    if (it != monitorResolutions.end() && it->second.IsValid()) {
        return it->second;
    }
    return std::nullopt;
}

void AppConfig::SetMonitorResolutionOverride(std::wstring_view deviceName, Size size) {
    const std::wstring key = SanitizeMonitorKey(deviceName);
    if (!key.empty() && size.IsValid()) {
        monitorResolutions[key] = size;
    }
}

bool IsSupportedImageExtension(std::wstring_view path) noexcept {
    const std::size_t slashPos = path.find_last_of(L"\\/");
    const std::wstring_view filename =
        (slashPos == std::wstring_view::npos) ? path : path.substr(slashPos + 1);

    const std::size_t dotPos = filename.find_last_of(L'.');
    if (dotPos == std::wstring_view::npos || dotPos + 1 >= filename.size()) {
        return false;
    }

    const std::wstring ext = ToLowerAscii(filename.substr(dotPos));
    return ext == L".jpg" || ext == L".jpeg" || ext == L".png" || ext == L".bmp";
}

std::wstring SanitizeMonitorKey(std::wstring_view deviceName) {
    std::wstring result;
    result.reserve(deviceName.size());
    for (wchar_t ch : deviceName) {
        if ((ch >= L'a' && ch <= L'z') ||
            (ch >= L'A' && ch <= L'Z') ||
            (ch >= L'0' && ch <= L'9') ||
            ch == L'_' || ch == L'-') {
            result.push_back(ch);
        }
    }
    if (result.empty()) {
        return L"Monitor";
    }
    return result;
}

std::optional<Size> ParseResolution(std::wstring_view text) noexcept {
    text = TrimWhitespace(text);
    const std::size_t sepPos = text.find_first_of(L"xX");
    if (sepPos == std::wstring_view::npos) {
        return std::nullopt;
    }

    const std::wstring_view widthPart = text.substr(0, sepPos);
    const std::wstring_view heightPart = text.substr(sepPos + 1);
    const auto width = ParsePositiveInt(widthPart);
    const auto height = ParsePositiveInt(heightPart);
    if (!width.has_value() || !height.has_value()) {
        return std::nullopt;
    }

    return Size{*width, *height};
}

std::wstring FormatResolution(Size size) {
    std::wostringstream out;
    out << size.width << L"x" << size.height;
    return out.str();
}

std::vector<MonitorDescriptor> ApplyMonitorResolutionOverrides(
    std::vector<MonitorDescriptor> monitors,
    const AppConfig& config) {
    for (auto& monitor : monitors) {
        if (const auto overrideSize = config.GetMonitorResolutionOverride(monitor.deviceName)) {
            monitor.screenBounds.width = overrideSize->width;
            monitor.screenBounds.height = overrideSize->height;
        }
    }
    return monitors;
}

std::wstring SelectStartupImage(
    const AppConfig& config,
    const std::vector<std::wstring>& exeDirectoryFiles,
    const std::function<bool(const std::wstring&)>& fileExists) {
    if (!config.imagePath.empty() &&
        IsSupportedImageExtension(config.imagePath) &&
        fileExists && fileExists(config.imagePath)) {
        return config.imagePath;
    }

    std::vector<std::wstring> candidates;
    for (const auto& filePath : exeDirectoryFiles) {
        if (IsSupportedImageExtension(filePath) && (!fileExists || fileExists(filePath))) {
            candidates.push_back(filePath);
        }
    }

    if (candidates.empty()) {
        return {};
    }

    std::sort(candidates.begin(), candidates.end(), [](const std::wstring& a, const std::wstring& b) {
        const std::wstring la = ToLowerAscii(a);
        const std::wstring lb = ToLowerAscii(b);
        if (la != lb) {
            return la < lb;
        }
        return a < b;
    });

    return candidates.front();
}

AppConfig ParseIniText(std::wstring_view iniText) {
    AppConfig config{};
    std::wstring currentSection;

    std::size_t start = 0;
    while (start <= iniText.size()) {
        const std::size_t end = iniText.find(L'\n', start);
        std::wstring_view line = (end == std::wstring_view::npos)
            ? iniText.substr(start)
            : iniText.substr(start, end - start);

        if (!line.empty() && line.back() == L'\r') {
            line.remove_suffix(1);
        }

        // Strip UTF-8/UTF-16 BOM if present at beginning of file.
        if (start == 0 && !line.empty() && line.front() == static_cast<wchar_t>(0xFEFF)) {
            line.remove_prefix(1);
        }

        line = TrimWhitespace(line);
        if (!line.empty() && line.front() != L';' && line.front() != L'#') {
            if (line.front() == L'[' && line.back() == L']' && line.size() >= 2) {
                currentSection = ToLowerAscii(TrimWhitespace(line.substr(1, line.size() - 2)));
            } else {
                const std::size_t eqPos = line.find(L'=');
                if (eqPos != std::wstring_view::npos) {
                    const std::wstring_view rawKey = TrimWhitespace(line.substr(0, eqPos));
                    const std::wstring_view rawValue = TrimWhitespace(line.substr(eqPos + 1));

                    if (currentSection == L"general") {
                        const std::wstring keyLower = ToLowerAscii(rawKey);
                        if (keyLower == L"imagepath") {
                            config.imagePath = std::wstring(rawValue);
                        } else if (keyLower == L"defaultmode") {
                            if (const auto mode = ParseScalingMode(rawValue)) {
                                config.defaultMode = *mode;
                            }
                        } else if (keyLower == L"visible") {
                            config.visible = ParseBoolValue(rawValue, config.visible);
                        }
                    } else if (currentSection == L"monitors") {
                        const std::wstring key = SanitizeMonitorKey(rawKey);
                        if (const auto mode = ParseScalingMode(rawValue)) {
                            config.monitorModes[key] = *mode;
                        }
                    } else if (currentSection == L"monitorresolutions") {
                        const std::wstring key = SanitizeMonitorKey(rawKey);
                        if (const auto res = ParseResolution(rawValue)) {
                            config.monitorResolutions[key] = *res;
                        }
                    }
                }
            }
        }

        if (end == std::wstring_view::npos) {
            break;
        }
        start = end + 1;
    }

    return config;
}

std::wstring SerializeIniText(const AppConfig& config) {
    std::wostringstream out;
    out << L"[" << kGeneralSection << L"]\r\n";
    out << kImagePathKey << L"=" << config.imagePath << L"\r\n";
    out << kDefaultModeKey << L"=" << ScalingModeToString(config.defaultMode) << L"\r\n";
    out << kVisibleKey << L"=" << (config.visible ? L"1" : L"0") << L"\r\n";
    out << L"\r\n";
    out << L"[" << kMonitorsSection << L"]\r\n";
    for (const auto& [monitorKey, mode] : config.monitorModes) {
        out << SanitizeMonitorKey(monitorKey) << L"=" << ScalingModeToString(mode) << L"\r\n";
    }
    if (!config.monitorResolutions.empty()) {
        out << L"\r\n";
        out << L"[" << kMonitorResolutionsSection << L"]\r\n";
        for (const auto& [monitorKey, size] : config.monitorResolutions) {
            if (size.IsValid()) {
                out << SanitizeMonitorKey(monitorKey) << L"=" << FormatResolution(size) << L"\r\n";
            }
        }
    }
    return out.str();
}

} // namespace bp::core
