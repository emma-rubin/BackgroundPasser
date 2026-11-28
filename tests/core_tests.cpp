#include "core/config.h"
#include "core/coordinates.h"
#include "core/geometry.h"
#include "core/scaling.h"

#include <cmath>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void ExpectTrue(bool condition, const char* expr, int line) {
    if (!condition) {
        std::cerr << "FAIL [line " << line << "]: " << expr << "\n";
        ++g_failures;
    }
}

template <typename T>
void ExpectEq(const T& actual, const T& expected, const char* expr, int line) {
    if (!(actual == expected)) {
        std::cerr << "FAIL [line " << line << "]: " << expr << "\n";
        ++g_failures;
    }
}

#define EXPECT_TRUE(cond) ExpectTrue((cond), #cond, __LINE__)
#define EXPECT_EQ(actual, expected) ExpectEq((actual), (expected), #actual " == " #expected, __LINE__)

using namespace bp::core;

void TestFillMode() {
    // Same aspect ratio (16:9 -> 16:9)
    {
        const RenderPlan plan = ComputeRenderPlan(Size{1280, 720}, Size{1920, 1080}, ScalingMode::Fill);
        EXPECT_TRUE(!plan.needsBackgroundClear);
        EXPECT_EQ(plan.commands.size(), std::size_t{1});
        EXPECT_EQ(plan.commands[0].sourceRect, (Rect{0, 0, 1280, 720}));
        EXPECT_EQ(plan.commands[0].destRect, (Rect{0, 0, 1920, 1080}));
    }

    // Portrait image (1000x2000) on Landscape monitor (1920x1080) -> crops top & bottom
    {
        const RenderPlan plan = ComputeRenderPlan(Size{1000, 2000}, Size{1920, 1080}, ScalingMode::Fill);
        EXPECT_TRUE(!plan.needsBackgroundClear);
        EXPECT_EQ(plan.commands.size(), std::size_t{1});
        const Rect& dst = plan.commands[0].destRect;
        EXPECT_EQ(dst.width, 1920);
        EXPECT_EQ(dst.height, 3840);
        EXPECT_EQ(dst.x, 0);
        EXPECT_EQ(dst.y, -1380);
        EXPECT_TRUE(dst.Left() <= 0 && dst.Right() >= 1920);
        EXPECT_TRUE(dst.Top() <= 0 && dst.Bottom() >= 1080);
    }

    // Ultrawide landscape image (3440x1440) on Portrait monitor (1080x1920) -> crops left & right
    {
        const RenderPlan plan = ComputeRenderPlan(Size{3440, 1440}, Size{1080, 1920}, ScalingMode::Fill);
        EXPECT_TRUE(!plan.needsBackgroundClear);
        EXPECT_EQ(plan.commands.size(), std::size_t{1});
        const Rect& dst = plan.commands[0].destRect;
        EXPECT_TRUE(dst.Left() <= 0 && dst.Right() >= 1080);
        EXPECT_TRUE(dst.Top() <= 0 && dst.Bottom() >= 1920);
        EXPECT_EQ(dst.height, 1920);
        EXPECT_TRUE(dst.width > 1080);
        EXPECT_TRUE(dst.x < 0);
        EXPECT_EQ(dst.y, 0);
    }

    // Odd aspect ratio check: guarantees zero 1px gap
    {
        const RenderPlan plan = ComputeRenderPlan(Size{1333, 751}, Size{2560, 1440}, ScalingMode::Fill);
        EXPECT_EQ(plan.commands.size(), std::size_t{1});
        const Rect& dst = plan.commands[0].destRect;
        EXPECT_TRUE(dst.Left() <= 0 && dst.Right() >= 2560);
        EXPECT_TRUE(dst.Top() <= 0 && dst.Bottom() >= 1440);
    }
}

void TestFitMode() {
    // Portrait image (1000x2000) on Landscape monitor (1920x1080) -> pillarboxed
    {
        const RenderPlan plan = ComputeRenderPlan(Size{1000, 2000}, Size{1920, 1080}, ScalingMode::Fit);
        EXPECT_TRUE(plan.needsBackgroundClear);
        EXPECT_EQ(plan.commands.size(), std::size_t{1});
        const Rect& dst = plan.commands[0].destRect;
        EXPECT_EQ(dst.width, 540);
        EXPECT_EQ(dst.height, 1080);
        EXPECT_EQ(dst.x, 690);
        EXPECT_EQ(dst.y, 0);
    }

    // Landscape image (1920x1080) on Portrait monitor (1080x1920) -> letterboxed
    {
        const RenderPlan plan = ComputeRenderPlan(Size{1920, 1080}, Size{1080, 1920}, ScalingMode::Fit);
        EXPECT_TRUE(plan.needsBackgroundClear);
        EXPECT_EQ(plan.commands.size(), std::size_t{1});
        const Rect& dst = plan.commands[0].destRect;
        EXPECT_EQ(dst.width, 1080);
        EXPECT_EQ(dst.height, 608);
        EXPECT_EQ(dst.x, 0);
        EXPECT_EQ(dst.y, 656);
        EXPECT_TRUE(dst.Left() >= 0 && dst.Right() <= 1080);
        EXPECT_TRUE(dst.Top() >= 0 && dst.Bottom() <= 1920);
    }

    // Exact match -> no background clear needed
    {
        const RenderPlan plan = ComputeRenderPlan(Size{1920, 1080}, Size{1920, 1080}, ScalingMode::Fit);
        EXPECT_TRUE(!plan.needsBackgroundClear);
        EXPECT_EQ(plan.commands[0].destRect, (Rect{0, 0, 1920, 1080}));
    }
}

void TestStretchMode() {
    const RenderPlan plan = ComputeRenderPlan(Size{500, 1200}, Size{2560, 1080}, ScalingMode::Stretch);
    EXPECT_TRUE(!plan.needsBackgroundClear);
    EXPECT_EQ(plan.commands.size(), std::size_t{1});
    EXPECT_EQ(plan.commands[0].sourceRect, (Rect{0, 0, 500, 1200}));
    EXPECT_EQ(plan.commands[0].destRect, (Rect{0, 0, 2560, 1080}));
}

void TestTileMode() {
    // 400x300 tile across 1000x700 monitor => 3x3 tiles, right and bottom clipped
    const RenderPlan plan = ComputeRenderPlan(Size{400, 300}, Size{1000, 700}, ScalingMode::Tile);
    EXPECT_TRUE(!plan.needsBackgroundClear);
    EXPECT_EQ(plan.commands.size(), std::size_t{9});

    // Top-left full tile
    EXPECT_EQ(plan.commands[0].sourceRect, (Rect{0, 0, 400, 300}));
    EXPECT_EQ(plan.commands[0].destRect, (Rect{0, 0, 400, 300}));

    // Top-right clipped tile
    EXPECT_EQ(plan.commands[2].sourceRect, (Rect{0, 0, 200, 300}));
    EXPECT_EQ(plan.commands[2].destRect, (Rect{800, 0, 200, 300}));

    // Bottom-right clipped tile
    EXPECT_EQ(plan.commands[8].sourceRect, (Rect{0, 0, 200, 100}));
    EXPECT_EQ(plan.commands[8].destRect, (Rect{800, 600, 200, 100}));

    // Image larger than monitor -> single clipped tile
    const RenderPlan bigTile = ComputeRenderPlan(Size{4000, 3000}, Size{1920, 1080}, ScalingMode::Tile);
    EXPECT_EQ(bigTile.commands.size(), std::size_t{1});
    EXPECT_EQ(bigTile.commands[0].sourceRect, (Rect{0, 0, 1920, 1080}));
    EXPECT_EQ(bigTile.commands[0].destRect, (Rect{0, 0, 1920, 1080}));
}

void TestCenterMode() {
    // Smaller image -> centered with background clear
    {
        const RenderPlan plan = ComputeRenderPlan(Size{800, 600}, Size{1920, 1080}, ScalingMode::Center);
        EXPECT_TRUE(plan.needsBackgroundClear);
        EXPECT_EQ(plan.commands.size(), std::size_t{1});
        EXPECT_EQ(plan.commands[0].destRect, (Rect{560, 240, 800, 600}));
    }

    // Larger image -> centered with negative offsets, no background clear needed
    {
        const RenderPlan plan = ComputeRenderPlan(Size{3840, 2160}, Size{1920, 1080}, ScalingMode::Center);
        EXPECT_TRUE(!plan.needsBackgroundClear);
        EXPECT_EQ(plan.commands.size(), std::size_t{1});
        EXPECT_EQ(plan.commands[0].destRect, (Rect{-960, -540, 3840, 2160}));
    }

    // Portrait image taller than landscape monitor, narrower than width
    {
        const RenderPlan plan = ComputeRenderPlan(Size{1000, 2000}, Size{1920, 1080}, ScalingMode::Center);
        EXPECT_TRUE(plan.needsBackgroundClear);
        EXPECT_EQ(plan.commands[0].destRect, (Rect{460, -460, 1000, 2000}));
    }
}

void TestInvalidSizes() {
    const RenderPlan zeroImg = ComputeRenderPlan(Size{0, 100}, Size{1920, 1080}, ScalingMode::Fill);
    EXPECT_TRUE(zeroImg.needsBackgroundClear);
    EXPECT_TRUE(zeroImg.commands.empty());

    const RenderPlan negMon = ComputeRenderPlan(Size{1920, 1080}, Size{-100, 1080}, ScalingMode::Fit);
    EXPECT_TRUE(negMon.needsBackgroundClear);
    EXPECT_TRUE(negMon.commands.empty());
}

void TestMultiMonitorCoordinates() {
    // Three monitors:
    // Left portrait monitor at negative X & negative Y: (-1080, -420, 1080x1920)
    // Primary landscape monitor at origin: (0, 0, 2560x1440)
    // Right 4K monitor shifted down: (2560, 120, 3840x2160)
    const std::vector<MonitorDescriptor> monitors{
        MonitorDescriptor{L"\\\\.\\DISPLAY2", Rect{-1080, -420, 1080, 1920}, false},
        MonitorDescriptor{L"\\\\.\\DISPLAY3", Rect{2560, 120, 3840, 2160}, false},
        MonitorDescriptor{L"\\\\.\\DISPLAY1", Rect{0, 0, 2560, 1440}, true},
    };

    const Rect virtualBounds = ComputeVirtualDesktopBounds(monitors);
    EXPECT_EQ(virtualBounds, (Rect{-1080, -420, 7480, 2700}));

    // WorkerW client origin matches virtual desktop top-left (-1080, -420)
    const Point parentOrigin{virtualBounds.x, virtualBounds.y};

    const Rect leftInParent = MapScreenToParent(monitors[0].screenBounds, parentOrigin);
    EXPECT_EQ(leftInParent, (Rect{0, 0, 1080, 1920}));

    const Rect primaryInParent = MapScreenToParent(monitors[2].screenBounds, parentOrigin);
    EXPECT_EQ(primaryInParent, (Rect{1080, 420, 2560, 1440}));

    const Rect rightInParent = MapScreenToParent(monitors[1].screenBounds, parentOrigin);
    EXPECT_EQ(rightInParent, (Rect{3640, 540, 3840, 2160}));

    // Deterministic display sorting: primary first, then left-to-right
    const auto sorted = SortMonitorsForDisplay(monitors);
    EXPECT_EQ(sorted.size(), std::size_t{3});
    EXPECT_EQ(sorted[0].deviceName, std::wstring{L"\\\\.\\DISPLAY1"});
    EXPECT_EQ(sorted[1].deviceName, std::wstring{L"\\\\.\\DISPLAY2"});
    EXPECT_EQ(sorted[2].deviceName, std::wstring{L"\\\\.\\DISPLAY3"});

    // RTL Windows desktop (WS_EX_LAYOUTRTL on Progman/WorkerW, e.g. Hebrew/Arabic UI):
    // Child X is measured from the parent's right edge to the child's right edge.
    {
        // Single monitor 1920x1080 at (0,0) inside RTL Progman (0,0,1920x1080) -> local (0,0)
        const Rect rtlSingle = MapScreenToParent(
            Rect{0, 0, 1920, 1080},
            Rect{0, 0, 1920, 1080},
            true);
        EXPECT_EQ(rtlSingle, (Rect{0, 0, 1920, 1080}));

        // Multi-monitor RTL virtual desktop spanning (-1080, -420, 7480x2700), right edge = 6400:
        // Rightmost 4K monitor (2560..6400) -> localX = 6400 - 6400 = 0
        const Rect rtlRight = MapScreenToParent(monitors[1].screenBounds, virtualBounds, true);
        EXPECT_EQ(rtlRight, (Rect{0, 540, 3840, 2160}));

        // Primary center monitor (0..2560) -> localX = 6400 - 2560 = 3840
        const Rect rtlPrimary = MapScreenToParent(monitors[2].screenBounds, virtualBounds, true);
        EXPECT_EQ(rtlPrimary, (Rect{3840, 420, 2560, 1440}));

        // Leftmost portrait monitor (-1080..0) -> localX = 6400 - 0 = 6400
        const Rect rtlLeft = MapScreenToParent(monitors[0].screenBounds, virtualBounds, true);
        EXPECT_EQ(rtlLeft, (Rect{6400, 0, 1080, 1920}));

        // Same overload with LTR parent matches original behavior
        const Rect ltrPrimary = MapScreenToParent(monitors[2].screenBounds, virtualBounds, false);
        EXPECT_EQ(ltrPrimary, (Rect{1080, 420, 2560, 1440}));
    }
}

void TestConfigAndImageSelection() {
    // Scaling mode parsing / formatting
    EXPECT_EQ(ScalingModeToString(ScalingMode::Fill), std::wstring_view{L"Fill"});
    EXPECT_EQ(ScalingModeToString(ScalingMode::Fit), std::wstring_view{L"Fit"});
    EXPECT_EQ(ScalingModeToString(ScalingMode::Stretch), std::wstring_view{L"Stretch"});
    EXPECT_EQ(ScalingModeToString(ScalingMode::Tile), std::wstring_view{L"Tile"});
    EXPECT_EQ(ScalingModeToString(ScalingMode::Center), std::wstring_view{L"Center"});

    EXPECT_TRUE(ParseScalingMode(L"fill") == ScalingMode::Fill);
    EXPECT_TRUE(ParseScalingMode(L"  FIT \t") == ScalingMode::Fit);
    EXPECT_TRUE(ParseScalingMode(L"StReTcH") == ScalingMode::Stretch);
    EXPECT_TRUE(ParseScalingMode(L"Tile") == ScalingMode::Tile);
    EXPECT_TRUE(ParseScalingMode(L"CENTER") == ScalingMode::Center);
    EXPECT_TRUE(!ParseScalingMode(L"Zoom").has_value());

    // Extension filtering
    EXPECT_TRUE(IsSupportedImageExtension(L"C:\\Wallpapers\\photo.jpg"));
    EXPECT_TRUE(IsSupportedImageExtension(L"photo.JPEG"));
    EXPECT_TRUE(IsSupportedImageExtension(L"C:/dir/image.PnG"));
    EXPECT_TRUE(IsSupportedImageExtension(L"bitmap.bmp"));
    EXPECT_TRUE(!IsSupportedImageExtension(L"anim.gif"));
    EXPECT_TRUE(!IsSupportedImageExtension(L"readme.txt"));
    EXPECT_TRUE(!IsSupportedImageExtension(L"folder.jpg\\noext"));

    // Monitor key sanitization
    EXPECT_EQ(SanitizeMonitorKey(L"\\\\.\\DISPLAY1"), std::wstring{L"DISPLAY1"});
    EXPECT_EQ(SanitizeMonitorKey(L"\\\\.\\DISPLAY2"), std::wstring{L"DISPLAY2"});

    // INI parse and round-trip
    const std::wstring rawIni =
        L"\xFEFF; Sample config\r\n"
        L"[General]\r\n"
        L"ImagePath = C:\\Images\\mountain.png\r\n"
        L"DefaultMode = Fit\r\n"
        L"Visible = 0\r\n"
        L"\r\n"
        L"[Monitors]\r\n"
        L"DISPLAY1 = Fill\r\n"
        L"\\\\.\\DISPLAY2 = Tile\r\n"
        L"DISPLAY3 = InvalidMode\r\n";

    const AppConfig parsed = ParseIniText(rawIni);
    EXPECT_EQ(parsed.imagePath, std::wstring{L"C:\\Images\\mountain.png"});
    EXPECT_EQ(parsed.defaultMode, ScalingMode::Fit);
    EXPECT_TRUE(!parsed.visible);
    EXPECT_EQ(parsed.GetMonitorMode(L"\\\\.\\DISPLAY1"), ScalingMode::Fill);
    EXPECT_EQ(parsed.GetMonitorMode(L"\\\\.\\DISPLAY2"), ScalingMode::Tile);
    EXPECT_EQ(parsed.GetMonitorMode(L"\\\\.\\DISPLAY3"), ScalingMode::Fit); // falls back to default

    const std::wstring serialized = SerializeIniText(parsed);
    const AppConfig reparsed = ParseIniText(serialized);
    EXPECT_EQ(reparsed, parsed);

    // Startup image selection: saved image exists -> prefer saved image
    const std::set<std::wstring> existingFiles{
        L"C:\\Images\\mountain.png",
        L"C:\\App\\zeta.jpg",
        L"C:\\App\\alpha.png",
    };
    const auto fileExists = [&](const std::wstring& path) {
        return existingFiles.count(path) > 0;
    };

    const std::vector<std::wstring> folderFiles{
        L"C:\\App\\config.ini",
        L"C:\\App\\zeta.jpg",
        L"C:\\App\\alpha.png",
    };

    EXPECT_EQ(
        SelectStartupImage(parsed, folderFiles, fileExists),
        std::wstring{L"C:\\Images\\mountain.png"});

    // Saved image missing -> falls back to alphabetically first valid image in exe folder
    AppConfig missingSaved = parsed;
    missingSaved.imagePath = L"C:\\Images\\deleted.png";
    EXPECT_EQ(
        SelectStartupImage(missingSaved, folderFiles, fileExists),
        std::wstring{L"C:\\App\\alpha.png"});

    // No valid images anywhere -> empty string
    EXPECT_EQ(
        SelectStartupImage(AppConfig{}, {L"C:\\App\\readme.txt"}, fileExists),
        std::wstring{});
}

void TestResolutionOverrides() {
    // Resolution parsing and formatting
    EXPECT_TRUE(ParseResolution(L"1900x1200") == (Size{1900, 1200}));
    EXPECT_TRUE(ParseResolution(L"  2560 X 1440 \t") == (Size{2560, 1440}));
    EXPECT_TRUE(!ParseResolution(L"0x1200").has_value());
    EXPECT_TRUE(!ParseResolution(L"-1900x1200").has_value());
    EXPECT_TRUE(!ParseResolution(L"1900").has_value());
    EXPECT_TRUE(!ParseResolution(L"1900x").has_value());
    EXPECT_TRUE(!ParseResolution(L"1900x1200x60").has_value());
    EXPECT_TRUE(!ParseResolution(L"abcxdef").has_value());
    EXPECT_EQ(FormatResolution(Size{1900, 1200}), std::wstring{L"1900x1200"});

    // INI round-trip with [MonitorResolutions]
    const std::wstring rawIni =
        L"[General]\r\n"
        L"ImagePath=C:\\Images\\bg.png\r\n"
        L"DefaultMode=Fill\r\n"
        L"Visible=1\r\n"
        L"\r\n"
        L"[Monitors]\r\n"
        L"DISPLAY1=Fill\r\n"
        L"\r\n"
        L"[MonitorResolutions]\r\n"
        L"DISPLAY1 = 1900x1200\r\n"
        L"\\\\.\\DISPLAY2 = 2560X1600\r\n"
        L"DISPLAY3 = invalid\r\n";

    const AppConfig parsed = ParseIniText(rawIni);
    EXPECT_TRUE(parsed.GetMonitorResolutionOverride(L"\\\\.\\DISPLAY1") == (Size{1900, 1200}));
    EXPECT_TRUE(parsed.GetMonitorResolutionOverride(L"\\\\.\\DISPLAY2") == (Size{2560, 1600}));
    EXPECT_TRUE(!parsed.GetMonitorResolutionOverride(L"\\\\.\\DISPLAY3").has_value());

    const AppConfig reparsed = ParseIniText(SerializeIniText(parsed));
    EXPECT_EQ(reparsed, parsed);

    // Apply overrides: preserves x/y offsets (including negative coordinates) and leaves other monitors untouched
    const std::vector<MonitorDescriptor> monitors{
        MonitorDescriptor{L"\\\\.\\DISPLAY1", Rect{0, 0, 1900, 1080}, true},
        MonitorDescriptor{L"\\\\.\\DISPLAY2", Rect{-1920, -120, 1920, 1080}, false},
        MonitorDescriptor{L"\\\\.\\DISPLAY3", Rect{1900, 0, 1280, 720}, false},
    };

    const auto adjusted = ApplyMonitorResolutionOverrides(monitors, parsed);
    EXPECT_EQ(adjusted[0].screenBounds, (Rect{0, 0, 1900, 1200}));
    EXPECT_EQ(adjusted[1].screenBounds, (Rect{-1920, -120, 2560, 1600}));
    EXPECT_EQ(adjusted[2].screenBounds, (Rect{1900, 0, 1280, 720}));
}

} // namespace

int main() {
    TestFillMode();
    TestFitMode();
    TestStretchMode();
    TestTileMode();
    TestCenterMode();
    TestInvalidSizes();
    TestMultiMonitorCoordinates();
    TestConfigAndImageSelection();
    TestResolutionOverrides();

    if (g_failures == 0) {
        std::cout << "All core tests passed.\n";
        return 0;
    }

    std::cerr << g_failures << " test failure(s).\n";
    return 1;
}
