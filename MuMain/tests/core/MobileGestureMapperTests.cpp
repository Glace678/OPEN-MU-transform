#include <doctest.h>

#include <algorithm>
#include <utility>

#include "Core/Input/MobileGestureMapper.h"

using Core::Input::MobileGestureActionType;
using Core::Input::MobileGestureMapper;
using Core::Input::TouchPhase;
using Core::Input::TouchSample;

namespace
{
bool Has(const Core::Input::MobileGestureActions& actions, MobileGestureActionType type)
{
    return std::any_of(actions.begin(), actions.end(), [type](const auto& action) { return action.type == type; });
}
}

TEST_CASE("single-finger drag preserves the legacy left mouse contract")
{
    MobileGestureMapper mapper;
    auto                down = mapper.Handle({1, TouchPhase::Down, 0.2f, 0.6f, 100});
    CHECK(Has(down, MobileGestureActionType::PointerMove));
    CHECK(Has(down, MobileGestureActionType::LeftButtonDown));

    auto move = mapper.Handle({1, TouchPhase::Move, 0.35f, 0.55f, 130});
    CHECK(Has(move, MobileGestureActionType::PointerMove));

    auto up = mapper.Handle({1, TouchPhase::Up, 0.35f, 0.55f, 180});
    CHECK(Has(up, MobileGestureActionType::LeftButtonUp));
}

TEST_CASE("gesture action batches remain bounded when a caller appends too many")
{
    Core::Input::MobileGestureActions actions;
    actions.push_back({MobileGestureActionType::PointerMove, 0.0f, 0.0f});
    actions.push_back({MobileGestureActionType::LeftButtonDown, 0.0f, 0.0f});
    actions.push_back({MobileGestureActionType::LeftButtonUp, 0.0f, 0.0f});
    actions.push_back({MobileGestureActionType::RightButtonDown, 0.0f, 0.0f});

    CHECK(actions.size() == 3);
    CHECK(std::count_if(actions.begin(), actions.end(), [](const auto& action) {
              return action.type == MobileGestureActionType::RightButtonDown;
          }) == 0);
}

TEST_CASE("right-half double tap casts with the legacy right mouse button")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, 0.75f, 0.5f, 100});
    mapper.Handle({1, TouchPhase::Up, 0.75f, 0.5f, 160});

    auto secondDown = mapper.Handle({2, TouchPhase::Down, 0.76f, 0.51f, 300});
    CHECK_FALSE(Has(secondDown, MobileGestureActionType::RightButtonDown));
    CHECK_FALSE(Has(secondDown, MobileGestureActionType::LeftButtonDown));
    auto secondUp = mapper.Handle({2, TouchPhase::Up, 0.76f, 0.51f, 350});
    REQUIRE(secondUp.size() == 3);
    CHECK(secondUp.begin()[1].type == MobileGestureActionType::RightButtonDown);
    CHECK(secondUp.begin()[2].type == MobileGestureActionType::RightButtonUp);
}

TEST_CASE("rapid menu taps remain left clicks and cannot cast a skill")
{
    MobileGestureMapper mapper;
    mapper.SetWorldGesturesEnabled(false);
    mapper.Handle({1, TouchPhase::Down, 0.75f, 0.5f, 100});
    mapper.Handle({1, TouchPhase::Up, 0.75f, 0.5f, 140});

    auto secondDown = mapper.Handle({2, TouchPhase::Down, 0.75f, 0.5f, 220});
    CHECK(Has(secondDown, MobileGestureActionType::LeftButtonDown));
    CHECK_FALSE(Has(secondDown, MobileGestureActionType::RightButtonDown));
}

TEST_CASE("double-tap recognition includes exact time and distance boundaries")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, 0.70f, 0.50f, 100});
    mapper.Handle({1, TouchPhase::Up, 0.70f, 0.50f, 170});

    const auto boundary = mapper.Handle({2, TouchPhase::Down, 0.765f, 0.50f, 500});
    CHECK_FALSE(Has(boundary, MobileGestureActionType::LeftButtonDown));
    CHECK(Has(mapper.Handle({2, TouchPhase::Up, 0.765f, 0.50f, 520}), MobileGestureActionType::RightButtonDown));

    MobileGestureMapper lateMapper;
    lateMapper.Handle({1, TouchPhase::Down, 0.70f, 0.50f, 100});
    lateMapper.Handle({1, TouchPhase::Up, 0.70f, 0.50f, 170});
    const auto late = lateMapper.Handle({2, TouchPhase::Down, 0.70f, 0.50f, 501});
    CHECK(Has(late, MobileGestureActionType::LeftButtonDown));
}

TEST_CASE("left-handed mode swaps action zones without mirroring pointer coordinates")
{
    MobileGestureMapper mapper;
    mapper.SetLeftHanded(true);
    mapper.Handle({1, TouchPhase::Down, 0.2f, 0.4f, 120});
    mapper.Handle({1, TouchPhase::Up, 0.2f, 0.4f, 180});
    const auto secondDown = mapper.Handle({2, TouchPhase::Down, 0.2f, 0.4f, 260});

    CHECK(Has(mapper.Handle({2, TouchPhase::Up, 0.2f, 0.4f, 280}), MobileGestureActionType::RightButtonDown));
    REQUIRE_FALSE(secondDown.empty());
    CHECK(secondDown.front().x == doctest::Approx(0.2f));
}

TEST_CASE("pinch and vertical two-finger motion control camera zoom")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, 0.4f, 0.5f, 100});
    mapper.Handle({2, TouchPhase::Down, 0.6f, 0.5f, 110});
    auto pinch = mapper.Handle({1, TouchPhase::Move, 0.32f, 0.5f, 150});
    CHECK(pinch.empty()); // await the other half of this sample
    CHECK(Has(mapper.Handle({1, TouchPhase::Move, 0.30f, 0.5f, 180}), MobileGestureActionType::ZoomIn));

    mapper.Reset();
    mapper.Handle({1, TouchPhase::Down, 0.4f, 0.6f, 200});
    mapper.Handle({2, TouchPhase::Down, 0.6f, 0.6f, 210});
    mapper.Handle({1, TouchPhase::Move, 0.4f, 0.50f, 240});
    CHECK(Has(mapper.Handle({2, TouchPhase::Move, 0.6f, 0.50f, 245}), MobileGestureActionType::ZoomIn));
}

TEST_CASE("captured contact cancellation clears ownership and double tap history")
{
    MobileGestureMapper mapper;
    mapper.CaptureNextContact();
    auto captured = mapper.Handle({1, TouchPhase::Down, 0.75f, 0.5f, 100});
    CHECK(Has(captured, MobileGestureActionType::PointerMove));
    CHECK_FALSE(Has(captured, MobileGestureActionType::LeftButtonDown));
    mapper.Handle({1, TouchPhase::Cancel, 0.75f, 0.5f, 140});

    auto next = mapper.Handle({2, TouchPhase::Down, 0.75f, 0.5f, 200});
    CHECK(Has(next, MobileGestureActionType::LeftButtonDown));
    CHECK_FALSE(Has(next, MobileGestureActionType::RightButtonDown));
}


TEST_CASE("three stationary fingers at different heights do not open map or settings on staggered lift")
{
    for (int first = 0; first < 3; ++first)
    {
        MobileGestureMapper g;
        const float ys[] = {0.18f, 0.45f, 0.79f};
        for (int i = 0; i < 3; ++i)
            g.Handle({i, TouchPhase::Down, 0.55f, ys[i], static_cast<unsigned>(100 + i)});
        for (int j = 0; j < 3; ++j)
        {
            const int id = (j + first) % 3;
            CHECK(g.Handle({id, TouchPhase::Up, 0.55f, ys[id], static_cast<unsigned>(120 + j)}).empty());
        }
    }
}

TEST_CASE("a round trip drag, long second tap or accepted UI/chord never casts")
{
    for (int interruption = 0; interruption < 7; ++interruption)
    {
        MobileGestureMapper g;
        g.Handle({1, TouchPhase::Down, .7f, .4f, 100});
        if (interruption == 0)
            g.Handle({1, TouchPhase::Move, .85f, .45f, 120});
        g.Handle({1, TouchPhase::Up, .7f, .4f, 150});
        auto down = g.Handle({2, TouchPhase::Down, .7f, .4f, 200});
        CHECK_FALSE(Has(down, MobileGestureActionType::RightButtonDown));
        if (interruption == 1)
            g.Handle({2, TouchPhase::Move, .85f, .4f, 225});
        if (interruption == 2)
        {
            g.SetWorldGesturesEnabled(false);
            g.SetWorldGesturesEnabled(true);
        }
        if (interruption == 3)
        {
            g.Handle({3, TouchPhase::Down, .55f, .4f, 215});
            g.Handle({3, TouchPhase::Up, .55f, .4f, 230});
        }
        if (interruption == 4)
            g.Handle({2, TouchPhase::Cancel, .7f, .4f, 220});
        if (interruption == 6)
            g.Handle({2, TouchPhase::Move, .70f, .80f, 220});
        CHECK_FALSE(Has(g.Handle({2, TouchPhase::Up, .7f, .4f, interruption == 5 ? 501u : 260u}),
                        MobileGestureActionType::RightButtonDown));
    }
}

TEST_CASE("menu or bottom bar owns the entire contact sequence until all fingers lift")
{
    MobileGestureMapper g;
    g.SetWorldGesturesEnabled(false);
    g.Handle({1, TouchPhase::Down, .4f, .9f, 100});
    g.SetWorldGesturesEnabled(true);
    g.Handle({2, TouchPhase::Down, .6f, .7f, 105});
    CHECK(g.Handle({1, TouchPhase::Move, .6f, .85f, 120}).empty());
    CHECK(g.Handle({2, TouchPhase::Move, .8f, .65f, 125}).empty());
    g.Handle({1, TouchPhase::Up, .6f, .85f, 150});
    g.Handle({2, TouchPhase::Up, .8f, .65f, 170});
    CHECK(Has(g.Handle({3, TouchPhase::Down, .7f, .4f, 200}), MobileGestureActionType::LeftButtonDown));
}

TEST_CASE("two parallel finger events advance one skill and do not zoom")
{
    MobileGestureMapper g;
    g.Handle({1, TouchPhase::Down, .3f, .4f, 100});
    g.Handle({2, TouchPhase::Down, .6f, .4f, 110});
    for (int i = 1; i <= 2; ++i)
    {
        CHECK(g.Handle({1, TouchPhase::Move, .3f + i * .09f, .4f, static_cast<unsigned>(110 + i * 40)}).empty());
        auto a = g.Handle({2, TouchPhase::Move, .6f + i * .09f, .4f, static_cast<unsigned>(111 + i * 40)});
        REQUIRE(a.size() == 1);
        CHECK(a.front().type == MobileGestureActionType::NextSkill);
    }
    CHECK(g.Handle({1, TouchPhase::Up, .48f, .4f, 210}).empty());
}

TEST_CASE("tap tolerance uses a circular screen-space distance across aspect ratios and buffer scales")
{
    for (const auto& [w, h] : {std::pair{640,480}, {1280,720}, {2340,1080}, {1080,2340}, {1366,1024}, {3840,2160}})
    for (float scale : {0.5f, 0.85f, 1.0f})
    for (bool horizontal : {false, true})
    for (bool inside : {false, true})
    {
        MobileGestureMapper g;
        g.SetViewportSize(static_cast<unsigned>(w*scale), static_cast<unsigned>(h*scale));
        float slop = static_cast<float>(std::min(w,h)) * (inside ? .03f : .05f);
        float dx = horizontal ? slop / w : 0.f, dy = horizontal ? 0.f : slop / h;
        g.Handle({1, TouchPhase::Down, .7f, .4f, 100});
        g.Handle({1, TouchPhase::Move, .7f + dx, .4f + dy, 110});
        g.Handle({1, TouchPhase::Up, .7f, .4f, 140});
        g.Handle({2, TouchPhase::Down, .7f, .4f, 200});
        CHECK(Has(g.Handle({2, TouchPhase::Up, .7f, .4f, 220}), MobileGestureActionType::RightButtonDown) == inside);
    }
}

TEST_CASE("per-finger cancellation suppresses residual contacts while a window reset clears all")
{
    MobileGestureMapper g;
    g.Handle({1, TouchPhase::Down, .4f, .3f, 100});
    CHECK(g.Handle({999, TouchPhase::Cancel, .4f, .3f, 110}).empty());
    CHECK(g.HasActiveContacts());
    g.Handle({2, TouchPhase::Down, .4f, .5f, 125});
    g.Handle({2, TouchPhase::Cancel, .4f, .5f, 135});
    CHECK(g.HasActiveContacts());
    CHECK(g.Handle({3, TouchPhase::Down, .6f, .3f, 150}).empty());
    CHECK(g.Handle({1, TouchPhase::Move, .2f, .7f, 160}).empty());
    CHECK(g.Handle({3, TouchPhase::Move, .8f, .7f, 170}).empty());
    CHECK(g.CancelAll().empty());
    CHECK_FALSE(g.HasActiveContacts());
    CHECK(g.Handle({1, TouchPhase::Up, .2f, .7f, 180}).empty());
    CHECK(Has(g.Handle({1, TouchPhase::Down, .8f, .4f, 190}), MobileGestureActionType::LeftButtonDown));
    CHECK(Has(g.CancelAll(), MobileGestureActionType::CancelLeftButton));
}

TEST_CASE("two-finger ratio hysteresis prevents false zoom on natural pan spread and staggered lift")
{
    MobileGestureMapper g;
    g.Handle({1, TouchPhase::Down, 0.30f, 0.50f, 100});
    g.Handle({2, TouchPhase::Down, 0.50f, 0.50f, 105});

    // Horizontal pan with natural thumb spread (+0.058 distance delta) chooses skill switch, not zoom.
    CHECK(g.Handle({1, TouchPhase::Move, 0.36f, 0.51f, 140}).empty());
    auto pan = g.Handle({2, TouchPhase::Move, 0.618f, 0.51f, 166});
    REQUIRE(pan.size() == 1);
    CHECK(pan.front().type == MobileGestureActionType::NextSkill);

    // Axis lock suppresses mid-swipe vertical wobble below the 1.5x breakout ratio.
    CHECK(g.Handle({1, TouchPhase::Move, 0.42f, 0.59f, 190}).empty());
    auto wobble = g.Handle({2, TouchPhase::Move, 0.678f, 0.59f, 196});
    CHECK_FALSE(Has(wobble, MobileGestureActionType::ZoomIn));
    CHECK_FALSE(Has(wobble, MobileGestureActionType::ZoomOut));

    // Staggered lift after a single-finger lead move does not fire a bogus pinch zoom.
    g.Reset();
    g.Handle({1, TouchPhase::Down, 0.35f, 0.50f, 300});
    g.Handle({2, TouchPhase::Down, 0.55f, 0.50f, 305});
    CHECK(g.Handle({1, TouchPhase::Move, 0.28f, 0.50f, 340}).empty());
    CHECK(g.Handle({1, TouchPhase::Up, 0.28f, 0.50f, 355}).empty());
}
