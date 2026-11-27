#pragma once

#include "core/config.h"

#include <string>
#include <vector>

namespace bp::app {

[[nodiscard]] std::wstring GetExecutablePath();
[[nodiscard]] std::wstring GetExecutableDirectory();
[[nodiscard]] std::wstring GetConfigIniPath(const std::wstring& exeDir);
[[nodiscard]] bool FileExists(const std::wstring& path);
[[nodiscard]] std::vector<std::wstring> ListFilesInDirectory(const std::wstring& dirPath);

[[nodiscard]] bp::core::AppConfig LoadConfigFromIni(const std::wstring& iniPath);
void SaveConfigToIni(const std::wstring& iniPath, const bp::core::AppConfig& config);

} // namespace bp::app
