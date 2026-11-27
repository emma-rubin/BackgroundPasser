#include "app/ini_storage.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>
#include <vector>

namespace bp::app {

namespace {

std::wstring ReadIniString(
    const std::wstring& iniPath,
    const wchar_t* section,
    const wchar_t* key,
    const wchar_t* defaultValue) {
    std::vector<wchar_t> buffer(1024, L'\0');
    for (;;) {
        const DWORD written = GetPrivateProfileStringW(
            section,
            key,
            defaultValue,
            buffer.data(),
            static_cast<DWORD>(buffer.size()),
            iniPath.c_str());
        if (written < buffer.size() - 2) {
            return std::wstring(buffer.data(), written);
        }
        if (buffer.size() >= 32768) {
            return std::wstring(buffer.data(), written);
        }
        buffer.resize(buffer.size() * 2, L'\0');
    }
}

} // namespace

std::wstring GetExecutablePath() {
    std::vector<wchar_t> buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(
            nullptr,
            buffer.data(),
            static_cast<DWORD>(buffer.size()));
        if (len == 0) {
            return {};
        }
        if (len < buffer.size() - 1) {
            return std::wstring(buffer.data(), len);
        }
        if (buffer.size() >= 32768) {
            return {};
        }
        buffer.resize(buffer.size() * 2, L'\0');
    }
}

std::wstring GetExecutableDirectory() {
    const std::wstring fullPath = GetExecutablePath();
    const std::size_t slashPos = fullPath.find_last_of(L"\\/");
    if (slashPos == std::wstring::npos) {
        return {};
    }
    return fullPath.substr(0, slashPos);
}

std::wstring GetConfigIniPath(const std::wstring& exeDir) {
    if (exeDir.empty()) {
        return L"config.ini";
    }
    if (exeDir.back() == L'\\' || exeDir.back() == L'/') {
        return exeDir + L"config.ini";
    }
    return exeDir + L"\\config.ini";
}

bool FileExists(const std::wstring& path) {
    if (path.empty()) {
        return false;
    }
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::vector<std::wstring> ListFilesInDirectory(const std::wstring& dirPath) {
    std::vector<std::wstring> results;
    if (dirPath.empty()) {
        return results;
    }

    const std::wstring prefix =
        (dirPath.back() == L'\\' || dirPath.back() == L'/') ? dirPath : (dirPath + L"\\");
    const std::wstring pattern = prefix + L"*";

    WIN32_FIND_DATAW findData{};
    HANDLE findHandle = FindFirstFileW(pattern.c_str(), &findData);
    if (findHandle == INVALID_HANDLE_VALUE) {
        return results;
    }

    do {
        if ((findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            results.push_back(prefix + findData.cFileName);
        }
    } while (FindNextFileW(findHandle, &findData) != FALSE);

    FindClose(findHandle);
    return results;
}

bp::core::AppConfig LoadConfigFromIni(const std::wstring& iniPath) {
    bp::core::AppConfig config{};
    if (!FileExists(iniPath)) {
        return config;
    }

    config.imagePath = ReadIniString(
        iniPath,
        bp::core::kGeneralSection.data(),
        bp::core::kImagePathKey.data(),
        L"");

    const std::wstring defaultModeStr = ReadIniString(
        iniPath,
        bp::core::kGeneralSection.data(),
        bp::core::kDefaultModeKey.data(),
        L"Fill");
    if (const auto parsed = bp::core::ParseScalingMode(defaultModeStr)) {
        config.defaultMode = *parsed;
    }

    const std::wstring visibleStr = ReadIniString(
        iniPath,
        bp::core::kGeneralSection.data(),
        bp::core::kVisibleKey.data(),
        L"1");
    config.visible = (visibleStr != L"0" && visibleStr != L"false" && visibleStr != L"FALSE");

    // Read all key=value pairs in [Monitors]
    std::vector<wchar_t> sectionBuf(4096, L'\0');
    DWORD charsRead = 0;
    for (;;) {
        charsRead = GetPrivateProfileSectionW(
            bp::core::kMonitorsSection.data(),
            sectionBuf.data(),
            static_cast<DWORD>(sectionBuf.size()),
            iniPath.c_str());
        if (charsRead < sectionBuf.size() - 2 || sectionBuf.size() >= 32768) {
            break;
        }
        sectionBuf.resize(sectionBuf.size() * 2, L'\0');
    }

    const wchar_t* cursor = sectionBuf.data();
    const wchar_t* end = sectionBuf.data() + charsRead;
    while (cursor < end && *cursor != L'\0') {
        const std::wstring_view entry(cursor);
        const std::size_t eqPos = entry.find(L'=');
        if (eqPos != std::wstring_view::npos) {
            const std::wstring_view key = entry.substr(0, eqPos);
            const std::wstring_view val = entry.substr(eqPos + 1);
            if (const auto mode = bp::core::ParseScalingMode(val)) {
                config.monitorModes[bp::core::SanitizeMonitorKey(key)] = *mode;
            }
        }
        cursor += entry.size() + 1;
    }

    // Read optional per-monitor resolution overrides in [MonitorResolutions]
    std::vector<wchar_t> resBuf(4096, L'\0');
    DWORD resCharsRead = 0;
    for (;;) {
        resCharsRead = GetPrivateProfileSectionW(
            bp::core::kMonitorResolutionsSection.data(),
            resBuf.data(),
            static_cast<DWORD>(resBuf.size()),
            iniPath.c_str());
        if (resCharsRead < resBuf.size() - 2 || resBuf.size() >= 32768) {
            break;
        }
        resBuf.resize(resBuf.size() * 2, L'\0');
    }

    const wchar_t* resCursor = resBuf.data();
    const wchar_t* resEnd = resBuf.data() + resCharsRead;
    while (resCursor < resEnd && *resCursor != L'\0') {
        const std::wstring_view entry(resCursor);
        const std::size_t eqPos = entry.find(L'=');
        if (eqPos != std::wstring_view::npos) {
            const std::wstring_view key = entry.substr(0, eqPos);
            const std::wstring_view val = entry.substr(eqPos + 1);
            if (const auto res = bp::core::ParseResolution(val)) {
                config.monitorResolutions[bp::core::SanitizeMonitorKey(key)] = *res;
            }
        }
        resCursor += entry.size() + 1;
    }

    return config;
}

void SaveConfigToIni(const std::wstring& iniPath, const bp::core::AppConfig& config) {
    WritePrivateProfileStringW(
        bp::core::kGeneralSection.data(),
        bp::core::kImagePathKey.data(),
        config.imagePath.c_str(),
        iniPath.c_str());

    const std::wstring defaultModeStr(bp::core::ScalingModeToString(config.defaultMode));
    WritePrivateProfileStringW(
        bp::core::kGeneralSection.data(),
        bp::core::kDefaultModeKey.data(),
        defaultModeStr.c_str(),
        iniPath.c_str());

    WritePrivateProfileStringW(
        bp::core::kGeneralSection.data(),
        bp::core::kVisibleKey.data(),
        config.visible ? L"1" : L"0",
        iniPath.c_str());

    for (const auto& [monitorKey, mode] : config.monitorModes) {
        const std::wstring sanitized = bp::core::SanitizeMonitorKey(monitorKey);
        const std::wstring modeStr(bp::core::ScalingModeToString(mode));
        WritePrivateProfileStringW(
            bp::core::kMonitorsSection.data(),
            sanitized.c_str(),
            modeStr.c_str(),
            iniPath.c_str());
    }

    for (const auto& [monitorKey, size] : config.monitorResolutions) {
        if (size.IsValid()) {
            const std::wstring sanitized = bp::core::SanitizeMonitorKey(monitorKey);
            const std::wstring resStr = bp::core::FormatResolution(size);
            WritePrivateProfileStringW(
                bp::core::kMonitorResolutionsSection.data(),
                sanitized.c_str(),
                resStr.c_str(),
                iniPath.c_str());
        }
    }
}

} // namespace bp::app
