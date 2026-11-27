#pragma once

#include <string>

namespace bp::app {

[[nodiscard]] std::wstring GetStartupShortcutPath();
[[nodiscard]] bool IsStartupEnabled();
[[nodiscard]] bool SetStartupEnabled(
    bool enable,
    const std::wstring& exePath,
    const std::wstring& workingDir);

} // namespace bp::app
