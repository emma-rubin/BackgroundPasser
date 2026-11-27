#pragma once

#include "core/geometry.h"
#include "core/scaling.h"

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <memory>
#include <string>

namespace bp::app {

class GdiplusSession {
public:
    GdiplusSession();
    ~GdiplusSession();

    GdiplusSession(const GdiplusSession&) = delete;
    GdiplusSession& operator=(const GdiplusSession&) = delete;

    [[nodiscard]] bool IsInitialized() const noexcept { return initialized_; }

private:
    ULONG_PTR token_ = 0;
    bool initialized_ = false;
};

class ImageRenderer {
public:
    ImageRenderer() = default;
    ~ImageRenderer() = default;

    ImageRenderer(const ImageRenderer&) = delete;
    ImageRenderer& operator=(const ImageRenderer&) = delete;

    bool LoadFromFile(const std::wstring& path);
    void Clear();

    [[nodiscard]] bool HasImage() const noexcept { return sourceBitmap_ != nullptr; }
    [[nodiscard]] const std::wstring& CurrentPath() const noexcept { return currentPath_; }
    [[nodiscard]] bp::core::Size ImageSize() const noexcept;

    [[nodiscard]] HBITMAP RenderToBitmap(
        bp::core::Size targetSize,
        bp::core::ScalingMode mode) const;

private:
    std::unique_ptr<Gdiplus::Bitmap> sourceBitmap_;
    std::wstring currentPath_;
};

} // namespace bp::app
