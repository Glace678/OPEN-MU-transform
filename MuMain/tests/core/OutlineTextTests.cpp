#include "doctest.h"
#include "Core/Platform/BundledFonts.h"
#include "Core/Platform/GameTextDC.h"
#include "Core/Text/TextLineWrap.h"
#include "Core/Text/UnicodeScalar.h"
#include "UI/Items/TooltipRows.h"
#include "UI/Chat/BalloonLayout.h"
#include <algorithm>
#include <array>
#include <numeric>
#include <string>
#include <vector>

using namespace Core::Text;
using mu::pixel::Region;

TEST_CASE("actual shipped vector faces preserve regional Han and weight with fractional stroke coverage")
{
    for (const auto r : {Region::Common, Region::Korean, Region::Traditional, Region::Japanese})
        for (bool bold : {false, true})
            for (char32_t cp : std::u32string_view(U"Valhalla Webzen 0123 账号戰盟あ한ếŻЇ"))
                CHECK(HasOutline(cp, bold, r));
    CHECK_FALSE(HasOutline(0x10ffff, false, Region::Common));
    auto render = [](Region r, bool bold) {
        mu::pixel::SetRegion(r);
        std::vector<std::uint8_t> bytes(256 * 48 * 3);
        PaintLabel(L"骨直返 W V Webzen", {28, bold}, {bytes.data(), 256, 48, 768}, 2, 3, {255, 255, 255}, {0, 0, 0});
        return bytes;
    };
    const auto            english = render(Region::Common, false);
    std::array<bool, 256> levels{};
    for (auto a : english)
        levels[a] = true;
    CHECK(std::count(levels.begin(), levels.end(), true) > 64);
    CHECK(english != render(Region::Japanese, false));
    CHECK(english != render(Region::Traditional, false));
    const auto bold = render(Region::Common, true);
    CHECK(std::accumulate(bold.begin(), bold.end(), 0ULL) > std::accumulate(english.begin(), english.end(), 0ULL));
    const int missing = MeasureLabel(L"\U0010ffff", {24, false});
    CHECK(missing == mu::pixel::Measure(mu::pixel::GameAtlas(), Region::Common, L"\ufffd", 24));
}

TEST_CASE("native widths, line rows and four role sizes fit five real screens and three presets")
{
    using UI::Items::Tooltip::WrappedRows;
    using UI::Items::Tooltip::SourceRow;
    const std::wstring longText =
        L"增加攻击速度和防御成功率，叠加后在战盟交易期间仍然生效。增加伤害吸收率并且提升抗性。";
    for (const auto [w, h] : {std::pair{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {3440, 1440}})
    {
        const auto scale = std::min(w / 640.f, h / 480.f);
        for (int preset : {0, 1, 2})
        {
            const int aux     = UIPixelHeight(preset, scale, FontRole::Auxiliary);
            const int body    = UIPixelHeight(preset, scale, FontRole::Body);
            const int heading = UIPixelHeight(preset, scale, FontRole::Heading);
            const int banner  = UIPixelHeight(preset, scale, FontRole::Banner);
            CHECK(aux < body);
            CHECK(body < heading);
            CHECK(heading < banner);
            CHECK(banner < body * 2);
            const int pad = int(std::ceil(3 * scale)), button = int(42 * scale);
            for (const wchar_t* label : {L"注册", L"修改密码", L"重置密码", L"Passwort zurücksetzen"})
            {
                const auto chosen = FitLabel(label, {aux, false}, button - 2 * pad, int(22 * scale));
                CHECK(chosen.height > 0);
                CHECK(MeasureLabel(label, chosen) + pad * 2 <= button);
                if (label[0] > 255)
                    CHECK(chosen.height == aux);
            }
            const int                limit = int(60 * scale);
            std::array<SourceRow, 2> inputs{{{longText, 5, false}, {L"力量\t+122", 2, true}}};
            WrappedRows              cache;
            const auto&              rows = cache.Get(inputs, limit, body, heading, 1);
            REQUIRE(rows.size() > 2);
            std::wstring recovered;
            for (std::size_t i = 0; i + 1 < rows.size(); ++i)
            {
                CHECK(MeasureLabel(rows[i].text, {body, false}) <= limit);
                CHECK(rows[i].color == 5);
                recovered += rows[i].text;
            }
            CHECK(recovered == longText);
            CHECK(rows.back().bold);
            const auto& wider = cache.Get(inputs, limit * 2, body, heading, 2);
            CHECK(wider.size() < 12);
        }
    }
}

TEST_CASE("coverage is multiplied by opacity; transparent, fading and full ink are monotone")
{
    for (unsigned opacity : {0u, 63u, 127u, 128u, 200u, 255u})
    {
        unsigned previous = 0;
        for (unsigned cover = 0; cover <= 255; ++cover)
        {
            const auto rgba = TintCoverage((opacity << 24) | 0x9f4733u, cover);
            CHECK((rgba & 0xffffffu) == 0x9f4733u);
            CHECK((rgba >> 24) == (opacity * cover + 127) / 255);
            CHECK((rgba >> 24) >= previous);
            previous = rgba >> 24;
        }
    }
}

TEST_CASE("cached widget handles remain valid when the user changes the preset")
{
    auto dc   = CreateCompatibleDC(nullptr);
    auto body = MuConfigureFontRole(FontRole::Body, nullptr, 14, FW_NORMAL);
    auto old  = SelectObject(dc, body);
    SIZE beforeChange{}, afterChange{};
    REQUIRE(MuGameTextExtent(dc, L"Valhalla", 8, &beforeChange));
    REQUIRE(MuConfigureFontRole(FontRole::Body, body, 29, FW_NORMAL) == body);
    REQUIRE(MuGameTextExtent(dc, L"Valhalla", 8, &afterChange));
    CHECK(beforeChange.cy == 14);
    CHECK(afterChange.cy == 29);
    CHECK(afterChange.cx > beforeChange.cx);
    SelectObject(dc, old);
    DeleteDC(dc);
    MuReleaseFontRole(body);
    CHECK(body == nullptr);
}

TEST_CASE("wrapping preserves explicit UTF-16 pairs and accent clusters on either wchar_t ABI")
{
    const wchar_t      hi = static_cast<wchar_t>(0xd83d), lo = static_cast<wchar_t>(0xde00);
    const std::wstring text    = {L'A', hi, lo, L'e', L'\u0301', L'B'};
    const auto         measure = [](const wchar_t* p, std::size_t n) { return MeasureLabel({p, n}, {22, false}); };
    const auto         lines   = WrapTextToWidth(text, measure(L"A", 1), measure);
    CHECK(std::accumulate(lines.begin(), lines.end(), std::wstring{}) == text);
    for (const auto& line : lines)
    {
        REQUIRE_FALSE(line.empty());
        CHECK(line.front() != lo);
        CHECK(line.front() != L'\u0301');
        CHECK(line.back() != hi);
    }
}

TEST_CASE("projected chat balloons wrap original speech and hit the same visible reference rectangle")
{
    const std::wstring speech = L"勇者大陆的守卫提醒你，战斗结束后回到城市领取本周任务奖励。";
    for (auto [w, h] : {std::pair{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {3440, 1440}})
    {
        const float            sx = w / 640.f, sy = h / 480.f;
        UI::Chat::BalloonLines run;
        run.Set(speech);
        for (int preset : {0, 1, 2})
        {
            const auto size   = UIPixelHeight(preset, sy);
            const int  budget = int(60 * sy);
            run.Reflow({size, false}, budget, preset + 1);
            REQUIRE(run.lines.size() > 1);
            CHECK(std::accumulate(run.lines.begin(), run.lines.end(), std::wstring{}) == speech);
            CHECK(run.width <= budget);
            const int width  = int(std::ceil(run.width / sx)) + 4;
            const int height = int(std::ceil(size / sy) * run.lines.size());
            for (auto [x, y] : {std::pair{0, 0}, {639, 479}, {310, 376}})
            {
                const auto r = UI::Chat::BalloonBounds::Constrain(x - width / 2, y - height, width, height);
                CHECK(r.x >= 2);
                CHECK(r.y >= 2);
                CHECK(r.x + r.w <= 638);
                CHECK(r.y + r.h <= 478);
                CHECK(r.Hit(r.x + r.w - 1, r.y + r.h - 1));
                CHECK_FALSE(r.Hit(r.x + r.w, r.y));
            }
        }
    }
}
