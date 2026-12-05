#include "doctest.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Platform/OutlinePackage.h"
#include "Core/Text/OutlineText.h"
#include <algorithm>
#include <vector>

// Compile the actual text engine against an empty immutable resource provider;
// the legacy atlas and both its rasterizer and measurement path are production.
namespace Core::Text
{
std::span<const std::uint8_t> OutlineBytes(OutlineFile)
{
    return {};
}
}

TEST_CASE("missing complete outline package preserves original pixel fallback metrics and paint")
{
    using namespace mu::pixel;
    const auto& atlas = GameAtlas();
    REQUIRE(atlas.valid());
    for (auto region : {Region::Common, Region::Japanese, Region::Traditional, Region::Korean})
    {
        SetRegion(region);
        for (bool bold : {false, true})
        {
            CHECK_FALSE(Core::Text::HasOutline(U'W', bold, region));
            for (auto text : {L"Webzen", L"骨 W e\u0301", L"\U0001f600\ufe0f"})
            {
                CHECK(Core::Text::MeasureLabel(text, {21, bold}) == Measure(atlas, region, text, 21));
                std::vector<std::uint8_t> expected(320 * 36 * 3), actual(expected);
                Paint(atlas, region, text, 21, bold, {expected.data(), 320, 36, 960}, 2, 1, {190, 200, 240},
                      {10, 20, 30});
                Core::Text::PaintLabel(text, {21, bold}, {actual.data(), 320, 36, 960}, 2, 1, {190, 200, 240},
                                       {10, 20, 30});
                CHECK(actual == expected);
                CHECK(*std::max_element(actual.begin(), actual.end()) > 100);
            }
        }
    }
}
