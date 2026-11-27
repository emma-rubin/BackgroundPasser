#pragma once

namespace bp::core {

struct Point {
    int x = 0;
    int y = 0;

    constexpr bool operator==(const Point&) const = default;
};

struct Size {
    int width = 0;
    int height = 0;

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return width > 0 && height > 0;
    }

    constexpr bool operator==(const Size&) const = default;
};

struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    [[nodiscard]] constexpr int Left() const noexcept { return x; }
    [[nodiscard]] constexpr int Top() const noexcept { return y; }
    [[nodiscard]] constexpr int Right() const noexcept { return x + width; }
    [[nodiscard]] constexpr int Bottom() const noexcept { return y + height; }
    [[nodiscard]] constexpr bool IsEmpty() const noexcept {
        return width <= 0 || height <= 0;
    }

    constexpr bool operator==(const Rect&) const = default;
};

} // namespace bp::core
