#include "app/image_renderer.h"

#include <cstdint>
#include <vector>

namespace bp::app {

namespace {

constexpr PROPID kExifOrientationTag = 0x0112;

void ApplyExifOrientation(Gdiplus::Bitmap& bitmap) {
    const UINT propSize = bitmap.GetPropertyItemSize(kExifOrientationTag);
    if (propSize == 0) {
        return;
    }

    std::vector<std::uint8_t> buffer(propSize);
    auto* item = reinterpret_cast<Gdiplus::PropertyItem*>(buffer.data());
    if (bitmap.GetPropertyItem(kExifOrientationTag, propSize, item) != Gdiplus::Ok) {
        return;
    }

    if (item->value == nullptr || item->length < sizeof(std::uint16_t)) {
        return;
    }

    const auto orientation = *reinterpret_cast<const std::uint16_t*>(item->value);
    switch (orientation) {
    case 2:
        bitmap.RotateFlip(Gdiplus::RotateNoneFlipX);
        break;
    case 3:
        bitmap.RotateFlip(Gdiplus::Rotate180FlipNone);
        break;
    case 4:
        bitmap.RotateFlip(Gdiplus::Rotate180FlipX);
        break;
    case 5:
        bitmap.RotateFlip(Gdiplus::Rotate90FlipX);
        break;
    case 6:
        bitmap.RotateFlip(Gdiplus::Rotate90FlipNone);
        break;
    case 7:
        bitmap.RotateFlip(Gdiplus::Rotate270FlipX);
        break;
    case 8:
        bitmap.RotateFlip(Gdiplus::Rotate270FlipNone);
        break;
    default:
        break;
    }
}

} // namespace

GdiplusSession::GdiplusSession() {
    Gdiplus::GdiplusStartupInput input{};
    if (Gdiplus::GdiplusStartup(&token_, &input, nullptr) == Gdiplus::Ok) {
        initialized_ = true;
    }
}

GdiplusSession::~GdiplusSession() {
    if (initialized_) {
        Gdiplus::GdiplusShutdown(token_);
        initialized_ = false;
        token_ = 0;
    }
}

bool ImageRenderer::LoadFromFile(const std::wstring& path) {
    if (path.empty()) {
        return false;
    }

    Gdiplus::Bitmap fileBitmap(path.c_str(), FALSE);
    if (fileBitmap.GetLastStatus() != Gdiplus::Ok) {
        return false;
    }

    ApplyExifOrientation(fileBitmap);

    const UINT width = fileBitmap.GetWidth();
    const UINT height = fileBitmap.GetHeight();
    if (width == 0 || height == 0) {
        return false;
    }

    // Copy into an independent in-memory 32bpp PARGB bitmap so the source file
    // is closed immediately and never stays locked on disk.
    auto inMemory = std::make_unique<Gdiplus::Bitmap>(
        static_cast<INT>(width),
        static_cast<INT>(height),
        PixelFormat32bppPARGB);
    if (inMemory->GetLastStatus() != Gdiplus::Ok) {
        return false;
    }

    {
        Gdiplus::Graphics copyGfx(inMemory.get());
        copyGfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        copyGfx.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
        copyGfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        const Gdiplus::Status status = copyGfx.DrawImage(
            &fileBitmap,
            0,
            0,
            static_cast<INT>(width),
            static_cast<INT>(height));
        if (status != Gdiplus::Ok) {
            return false;
        }
    }

    sourceBitmap_ = std::move(inMemory);
    currentPath_ = path;
    return true;
}

void ImageRenderer::Clear() {
    sourceBitmap_.reset();
    currentPath_.clear();
}

bp::core::Size ImageRenderer::ImageSize() const noexcept {
    if (!sourceBitmap_) {
        return {};
    }
    return bp::core::Size{
        static_cast<int>(sourceBitmap_->GetWidth()),
        static_cast<int>(sourceBitmap_->GetHeight()),
    };
}

HBITMAP ImageRenderer::RenderToBitmap(
    bp::core::Size targetSize,
    bp::core::ScalingMode mode) const {
    if (!targetSize.IsValid()) {
        return nullptr;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = targetSize.width;
    bmi.bmiHeader.biHeight = -targetSize.height; // top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HBITMAP dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);

    if (dib == nullptr) {
        return nullptr;
    }

    HDC memDc = CreateCompatibleDC(nullptr);
    if (memDc == nullptr) {
        DeleteObject(dib);
        return nullptr;
    }

    HGDIOBJ oldObj = SelectObject(memDc, dib);

    {
        Gdiplus::Graphics graphics(memDc);
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        graphics.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);

        // Always start with an opaque black canvas so Fit/Center letterboxing
        // and PNG alpha channels composite cleanly.
        graphics.Clear(Gdiplus::Color(255, 0, 0, 0));

        if (sourceBitmap_) {
            const bp::core::RenderPlan plan =
                bp::core::ComputeRenderPlan(ImageSize(), targetSize, mode);

            Gdiplus::ImageAttributes attrs;
            attrs.SetWrapMode(Gdiplus::WrapModeTileFlipXY);

            graphics.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            for (const auto& cmd : plan.commands) {
                const Gdiplus::Rect dst(
                    cmd.destRect.x,
                    cmd.destRect.y,
                    cmd.destRect.width,
                    cmd.destRect.height);
                graphics.DrawImage(
                    sourceBitmap_.get(),
                    dst,
                    cmd.sourceRect.x,
                    cmd.sourceRect.y,
                    cmd.sourceRect.width,
                    cmd.sourceRect.height,
                    Gdiplus::UnitPixel,
                    &attrs);
            }
        }
    }

    SelectObject(memDc, oldObj);
    DeleteDC(memDc);

    if (bits != nullptr) {
        auto* pixels = static_cast<std::uint32_t*>(bits);
        const std::size_t pixelCount =
            static_cast<std::size_t>(targetSize.width) * static_cast<std::size_t>(targetSize.height);
        for (std::size_t i = 0; i < pixelCount; ++i) {
            pixels[i] |= 0xFF000000u;
        }
    }

    return dib;
}

} // namespace bp::app
