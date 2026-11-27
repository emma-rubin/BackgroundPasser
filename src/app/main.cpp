#include "app/app_controller.h"
#include "app/image_renderer.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

int WINAPI wWinMain(
    HINSTANCE hInstance,
    HINSTANCE /*hPrevInstance*/,
    LPWSTR /*lpCmdLine*/,
    int /*nCmdShow*/) {
    // Prevent duplicate tray instances for the current user session.
    HANDLE instanceMutex = CreateMutexW(
        nullptr,
        FALSE,
        L"Local\\BackgroundPasserSingleInstanceMutex");
    if (instanceMutex != nullptr && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(instanceMutex);
        return 0;
    }

    int exitCode = 1;
    {
        bp::app::GdiplusSession gdiplus;
        if (gdiplus.IsInitialized()) {
            bp::app::AppController controller(hInstance);
            if (controller.Initialize()) {
                exitCode = controller.RunMessageLoop();
            }
        }
    }

    if (instanceMutex != nullptr) {
        CloseHandle(instanceMutex);
    }
    return exitCode;
}
