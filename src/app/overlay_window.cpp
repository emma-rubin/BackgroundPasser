#include "app/overlay_window.h"

#include "app/image_renderer.h"

namespace bp::app {

namespace {

constexpr wchar_t kOverlayClassName[] = L"BackgroundPasserOverlayWindowClass";

} // namespace

OverlayWindow::~OverlayWindow() {
    Destroy();
}

bool OverlayWindow::RegisterWindowClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &OverlayWindow::WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kOverlayClassName;

    if (RegisterClassExW(&wc) == 0) {
        return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }
    return true;
}

bool OverlayWindow::Create(
    HINSTANCE instance,
    const DesktopHost& host,
    const bp::core::MonitorDescriptor& monitor,
    bool visible) {
    Destroy();

    if (!host.IsValid() || monitor.screenBounds.IsEmpty()) {
        return false;
    }

    monitor_ = monitor;
    host_ = host;

    const bp::core::Rect localRect =
        bp::core::MapScreenToParent(
            monitor.screenBounds,
            host.parentScreenRect,
            host.isRtlParent);

    const DWORD initialExStyle = host.useLayeredChild
        ? 0u
        : static_cast<DWORD>(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE);

    hwnd_ = CreateWindowExW(
        initialExStyle,
        kOverlayClassName,
        L"",
        WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
        localRect.x,
        localRect.y,
        localRect.width,
        localRect.height,
        nullptr,
        nullptr,
        instance,
        this);

    if (hwnd_ == nullptr) {
        return false;
    }

    if (host.useLayeredChild) {
        const LONG_PTR style = GetWindowLongPtrW(hwnd_, GWL_STYLE);
        SetWindowLongPtrW(
            hwnd_,
            GWL_STYLE,
            (style & ~static_cast<LONG_PTR>(WS_POPUP)) | WS_CHILD);
    }

    SetParent(hwnd_, host.parentHwnd);

    if (host.useLayeredChild) {
        // Apply WS_EX_LAYERED and opaque alpha AFTER SetParent so Win32/DWM allocates
        // and registers the child layered surface under Progman (WS_EX_NOREDIRECTIONBITMAP).
        SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, WS_EX_LAYERED);
        SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
    }

    const UINT flags = SWP_NOACTIVATE | SWP_FRAMECHANGED |
                       (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
    SetWindowPos(
        hwnd_,
        host.insertAfterHwnd,
        localRect.x,
        localRect.y,
        localRect.width,
        localRect.height,
        flags);

    EnsureWorkerWAtBottom(host_);

    if (visible && host.useLayeredChild) {
        SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
        RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_UPDATENOW);
    }

    return true;
}

void OverlayWindow::Destroy() {
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    host_ = {};
    ReleaseBitmap();
}

void OverlayWindow::SetVisible(bool visible) {
    if (hwnd_ != nullptr) {
        if (visible) {
            SetWindowPos(
                hwnd_,
                host_.insertAfterHwnd,
                0,
                0,
                0,
                0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            EnsureWorkerWAtBottom(host_);
            if (host_.useLayeredChild) {
                SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
            }
            RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_UPDATENOW);
        } else {
            ShowWindow(hwnd_, SW_HIDE);
        }
    }
}

void OverlayWindow::UpdateRenderedBitmap(
    const ImageRenderer& renderer,
    bp::core::ScalingMode mode) {
    ReleaseBitmap();

    const bp::core::Size targetSize{
        monitor_.screenBounds.width,
        monitor_.screenBounds.height,
    };
    if (targetSize.IsValid()) {
        cachedBitmap_ = renderer.RenderToBitmap(targetSize, mode);
    }

    if (hwnd_ != nullptr) {
        if (host_.useLayeredChild) {
            SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
        }
        RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_UPDATENOW);
    }
}

void OverlayWindow::ReleaseBitmap() {
    if (cachedBitmap_ != nullptr) {
        DeleteObject(cachedBitmap_);
        cachedBitmap_ = nullptr;
    }
}

LRESULT CALLBACK OverlayWindow::WindowProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam) {
    OverlayWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        const auto* createStruct = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<OverlayWindow*>(createStruct->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<OverlayWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self != nullptr) {
        return self->HandleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT OverlayWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd_, &ps);
        Paint(hdc);
        EndPaint(hwnd_, &ps);
        return 0;
    }

    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case WM_NCHITTEST:
        return HTTRANSPARENT;

    default:
        return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }
}

void OverlayWindow::Paint(HDC hdc) {
    RECT clientRect{};
    GetClientRect(hwnd_, &clientRect);
    const int width = clientRect.right - clientRect.left;
    const int height = clientRect.bottom - clientRect.top;
    if (width <= 0 || height <= 0) {
        return;
    }

    if (cachedBitmap_ != nullptr) {
        HDC memDc = CreateCompatibleDC(hdc);
        if (memDc != nullptr) {
            HGDIOBJ oldObj = SelectObject(memDc, cachedBitmap_);
            BitBlt(hdc, 0, 0, width, height, memDc, 0, 0, SRCCOPY);
            SelectObject(memDc, oldObj);
            DeleteDC(memDc);
            return;
        }
    }

    HBRUSH blackBrush = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    FillRect(hdc, &clientRect, blackBrush);
}

} // namespace bp::app
