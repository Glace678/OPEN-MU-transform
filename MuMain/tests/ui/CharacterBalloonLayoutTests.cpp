#include <doctest.h>
#include <limits>
#include "Character/CharacterBalloonLayout.h"

using UI::CharacterSelection::LayoutBalloon;

TEST_CASE("character balloons fit content rather than a 118-art-pixel minimum")
{
    const auto layout = LayoutBalloon(2400, 1080, 3.75f, 2.25f, 1200, 550, 85, 22, 245);
    CHECK(layout.width == 120);
    CHECK(layout.width < 245);
    CHECK(layout.lineHeight == 27);
    CHECK(layout.height == 95);
}

TEST_CASE("long translated character labels cannot overlap adjacent panels")
{
    for (float scale : {1.f, 1.5f, 2.f, 3.75f, 4.5f})
    {
        const int  gap = int(64 * scale);
        const auto left =
            LayoutBalloon(int(640 * scale), 1080, scale, 2.25f, int(290 * scale), 600, int(150 * scale), 22, gap);
        const auto right =
            LayoutBalloon(int(640 * scale), 1080, scale, 2.25f, int(354 * scale), 600, int(150 * scale), 22, gap);
        CHECK(left.width <= gap - int(4 * scale));
        CHECK(left.centerX + (left.width + 1) / 2 < right.centerX - right.width / 2);
    }
}

TEST_CASE("character balloon bounds clamp safely at all viewport edges")
{
    for (const int centerX : {-50, 0, 639, 900})
        for (const int bottomY : {-50, 0, 479, 900})
        {
            const auto layout = LayoutBalloon(640, 480, 1.f, 1.f, centerX, bottomY, 80, 16, 640);
            CHECK(layout.centerX - layout.width / 2 >= 0);
            CHECK(layout.centerX + (layout.width + 1) / 2 <= 640);
            CHECK(layout.bottomY - layout.height >= 0);
            CHECK(layout.bottomY <= 480);
        }
}

TEST_CASE("character balloon returns zero layout for non-positive viewports")
{
    const int viewportPairs[][2] = {
        {0, 0},
        {0, 480},
        {640, 0},
        {-640, 480},
        {640, -480},
        {-10, -10},
    };
    for (const auto& viewport : viewportPairs)
    {
        const auto layout = LayoutBalloon(viewport[0], viewport[1], 1.f, 1.f, 0, 0, 80, 16, 0);
        CHECK(layout.width == 0);
        CHECK(layout.height == 0);
        CHECK(layout.centerX == 0);
        CHECK(layout.bottomY == 0);
        CHECK(layout.textTop == 0);
        CHECK(layout.lineHeight == 0);
    }
}

TEST_CASE("character balloon clamps safely on a 1x1 viewport")
{
    for (const int centerX : {-10, 0, 1, 10})
    {
        for (const int bottomY : {-10, 0, 1, 10})
        {
            const auto layout = LayoutBalloon(1, 1, 1.f, 1.f, centerX, bottomY, 80, 16, 0);
            CHECK(layout.width == 1);
            CHECK(layout.height == 1);
            CHECK(layout.centerX == 0);
            CHECK(layout.bottomY == 1);
        }
    }
}

TEST_CASE("character balloon sanitizes degenerate scales and negative text metrics")
{
    const float nanScale = std::numeric_limits<float>::quiet_NaN();
    const float infScale = std::numeric_limits<float>::infinity();
    const float degenerateScales[] = {0.f, -2.f, nanScale, infScale, -infScale};
    const auto  baseline           = LayoutBalloon(640, 480, 1.f, 1.f, 320, 240, 0, 0, 640);

    for (const float badScale : degenerateScales)
    {
        const auto layout = LayoutBalloon(640, 480, badScale, badScale, 320, 240, -25, -12, 640);
        CHECK(layout.width == baseline.width);
        CHECK(layout.height == baseline.height);
        CHECK(layout.centerX == baseline.centerX);
        CHECK(layout.bottomY == baseline.bottomY);
        CHECK(layout.textTop == baseline.textTop);
        CHECK(layout.lineHeight == baseline.lineHeight);
    }
}
