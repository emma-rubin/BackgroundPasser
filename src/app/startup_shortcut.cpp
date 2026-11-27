#include "app/startup_shortcut.h"

#include "app/ini_storage.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace bp::app {

namespace {

constexpr wchar_t kShortcutFileName[] = L"BackgroundPasser.lnk";

} // namespace

std::wstring GetStartupShortcutPath() {
    wchar_t startupDir[MAX_PATH]{};
    const HRESULT hr = SHGetFolderPathW(
        nullptr,
        CSIDL_STARTUP,
        nullptr,
        SHGFP_TYPE_CURRENT,
        startupDir);
    if (FAILED(hr) || startupDir[0] == L'\0') {
        return {};
    }

    std::wstring path(startupDir);
    if (path.back() != L'\\' && path.back() != L'/') {
        path.push_back(L'\\');
    }
    path += kShortcutFileName;
    return path;
}

bool IsStartupEnabled() {
    const std::wstring shortcutPath = GetStartupShortcutPath();
    return !shortcutPath.empty() && FileExists(shortcutPath);
}

bool SetStartupEnabled(
    bool enable,
    const std::wstring& exePath,
    const std::wstring& workingDir) {
    const std::wstring shortcutPath = GetStartupShortcutPath();
    if (shortcutPath.empty()) {
        return false;
    }

    if (!enable) {
        if (DeleteFileW(shortcutPath.c_str()) != FALSE) {
            return true;
        }
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    }

    if (exePath.empty()) {
        return false;
    }

    const HRESULT initHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool shouldUninit = (initHr == S_OK || initHr == S_FALSE);
    if (FAILED(initHr) && initHr != RPC_E_CHANGED_MODE) {
        return false;
    }

    bool succeeded = false;
    IShellLinkW* shellLink = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_ShellLink,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_IShellLinkW,
        reinterpret_cast<void**>(&shellLink));

    if (SUCCEEDED(hr) && shellLink != nullptr) {
        hr = shellLink->SetPath(exePath.c_str());
        if (SUCCEEDED(hr) && !workingDir.empty()) {
            hr = shellLink->SetWorkingDirectory(workingDir.c_str());
        }
        if (SUCCEEDED(hr)) {
            shellLink->SetDescription(L"Background Passer Desktop Image Overlay");
        }

        if (SUCCEEDED(hr)) {
            IPersistFile* persistFile = nullptr;
            hr = shellLink->QueryInterface(
                IID_IPersistFile,
                reinterpret_cast<void**>(&persistFile));
            if (SUCCEEDED(hr) && persistFile != nullptr) {
                hr = persistFile->Save(shortcutPath.c_str(), TRUE);
                succeeded = SUCCEEDED(hr);
                persistFile->Release();
            }
        }
        shellLink->Release();
    }

    if (shouldUninit) {
        CoUninitialize();
    }
    return succeeded;
}

} // namespace bp::app
