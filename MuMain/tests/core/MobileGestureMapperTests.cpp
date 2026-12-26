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

    auto move = mapper.Handle({1, TouchPhase::Move, 0.35f, 0.55f, 150});
    CHECK(Has(move, MobileGestureActionType::PointerMove));

    auto up = mapper.Handle({1, TouchPhase::Up, 0.35f, 0.55f, 200});
    CHECK(Has(up, MobileGestureActionType::LeftButtonUp));
}

TEST_CASE("gesture action batches remain bounded when a caller appends too many actions")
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
    REQUIRE(secondUp.size() == 2);
    CHECK(secondUp.begin()[1].type == MobileGestureActionType::RightButtonDown);
    CHECK_FALSE(Has(secondUp, MobileGestureActionType::RightButtonUp));
    CHECK(Has(mapper.FinishInputFrame(), MobileGestureActionType::RightButtonUp));
    CHECK(mapper.FinishInputFrame().empty());
}

TEST_CASE("rapid menu taps remain left clicks and cannot cast a skill")
{
    MobileGestureMapper mapper;
    mapper.SetWorldGesturesEnabled(false);
    mapper.Handle({1, TouchPhase::Down, 0.75f, 0.5f, 100});
    mapper.Handle({1, TouchPhase::Up, 0.75f, 0.5f, 160});
    const auto next = mapper.Handle({2, TouchPhase::Down, 0.75f, 0.5f, 200});
    CHECK(Has(next, MobileGestureActionType::LeftButtonDown));
    CHECK_FALSE(Has(next, MobileGestureActionType::RightButtonDown));
    mapper.Handle({2, TouchPhase::Up, 0.75f, 0.5f, 250});
    mapper.SetWorldGesturesEnabled(true);
    const auto world = mapper.Handle({3, TouchPhase::Down, 0.75f, 0.5f, 300});
    CHECK(Has(world, MobileGestureActionType::LeftButtonDown));
    CHECK_FALSE(Has(world, MobileGestureActionType::RightButtonDown));
}

TEST_CASE("multi-touch in a menu cancels its press without world commands")
{
    MobileGestureMapper mapper;
    mapper.SetWorldGesturesEnabled(false);
    mapper.Handle({1, TouchPhase::Down, 0.3f, 0.5f, 100});
    const auto second = mapper.Handle({2, TouchPhase::Down, 0.5f, 0.5f, 120});
    CHECK(Has(second, MobileGestureActionType::CancelLeftButton));
    CHECK_FALSE(Has(second, MobileGestureActionType::LeftButtonUp));
    CHECK(mapper.Handle({1, TouchPhase::Move, 0.1f, 0.5f, 150}).empty());
    CHECK(mapper.Handle({2, TouchPhase::Move, 0.9f, 0.5f, 170}).empty());
    CHECK(mapper.Handle({2, TouchPhase::Up, 0.9f, 0.5f, 190}).empty());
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
    const auto outsideWindow = lateMapper.Handle({2, TouchPhase::Down, 0.70f, 0.50f, 501});
    CHECK(Has(outsideWindow, MobileGestureActionType::LeftButtonDown));
    CHECK_FALSE(Has(outsideWindow, MobileGestureActionType::RightButtonDown));
}

TEST_CASE("touch coordinates are clamped after contact begins")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, 0.2f, 0.5f, 100});

    const auto move = mapper.Handle({1, TouchPhase::Move, -0.25f, 1.25f, 120});
    REQUIRE(move.size() == 1);
    CHECK(move.front().type == MobileGestureActionType::PointerMove);
    CHECK(move.front().x == 0.0f);
    CHECK(move.front().y == 1.0f);
}

TEST_CASE("left-handed mode swaps action zones without mirroring pointer coordinates")
{
    MobileGestureMapper mapper;
    mapper.SetLeftHanded(true);

    mapper.Handle({1, TouchPhase::Down, 0.2f, 0.4f, 100});
    mapper.Handle({1, TouchPhase::Up, 0.2f, 0.4f, 180});
    const auto secondDown = mapper.Handle({2, TouchPhase::Down, 0.2f, 0.4f, 260});

    CHECK(Has(mapper.Handle({2, TouchPhase::Up, 0.2f, 0.4f, 280}), MobileGestureActionType::RightButtonDown));
    REQUIRE_FALSE(secondDown.empty());
    CHECK(secondDown.front().x == doctest::Approx(0.2f));
}

TEST_CASE("two-finger gestures cancel held movement without producing a click")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, 0.3f, 0.5f, 100});
    auto second = mapper.Handle({2, TouchPhase::Down, 0.5f, 0.5f, 120});
    CHECK(Has(second, MobileGestureActionType::CancelLeftButton));
    CHECK_FALSE(Has(second, MobileGestureActionType::LeftButtonUp));

    mapper.Handle({1, TouchPhase::Move, 0.42f, 0.5f, 150});
    auto swipe = mapper.Handle({2, TouchPhase::Move, 0.62f, 0.5f, 150});
    CHECK(Has(swipe, MobileGestureActionType::NextSkill));
}

TEST_CASE("system cancellation clears a held touch without clicking")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, 0.2f, 0.5f, 100});
    const auto cancelled = mapper.Handle({1, TouchPhase::Cancel, 0.2f, 0.5f, 120});
    CHECK(Has(cancelled, MobileGestureActionType::CancelLeftButton));
    CHECK_FALSE(Has(cancelled, MobileGestureActionType::LeftButtonUp));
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
    mapper.Handle({1, TouchPhase::Move, 0.4f, 0.48f, 250});
    auto vertical = mapper.Handle({2, TouchPhase::Move, 0.6f, 0.48f, 250});
    CHECK(Has(vertical, MobileGestureActionType::ZoomIn));
}

TEST_CASE("three-finger vertical swipes open map and settings")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, 0.3f, 0.7f, 100});
    mapper.Handle({2, TouchPhase::Down, 0.5f, 0.7f, 110});
    mapper.Handle({3, TouchPhase::Down, 0.7f, 0.7f, 120});
    mapper.Handle({1, TouchPhase::Move, 0.3f, 0.45f, 170});
    mapper.Handle({2, TouchPhase::Move, 0.5f, 0.45f, 170});
    mapper.Handle({3, TouchPhase::Move, 0.7f, 0.45f, 170});
    auto up = mapper.Handle({3, TouchPhase::Up, 0.7f, 0.45f, 190});
    CHECK(Has(up, MobileGestureActionType::OpenMap));

    mapper.Reset();
    mapper.Handle({4, TouchPhase::Down, 0.3f, 0.3f, 300});
    mapper.Handle({5, TouchPhase::Down, 0.5f, 0.3f, 310});
    mapper.Handle({6, TouchPhase::Down, 0.7f, 0.3f, 320});
    mapper.Handle({4, TouchPhase::Move, 0.3f, 0.55f, 370});
    mapper.Handle({5, TouchPhase::Move, 0.5f, 0.55f, 370});
    mapper.Handle({6, TouchPhase::Move, 0.7f, 0.55f, 370});
    auto down = mapper.Handle({6, TouchPhase::Up, 0.7f, 0.55f, 390});
    CHECK(Has(down, MobileGestureActionType::OpenSettings));
}

TEST_CASE("captured item contact never creates primary or secondary mouse edges")
{
    MobileGestureMapper mapper;
    mapper.CaptureNextContact();
    const auto down = mapper.Handle({1, TouchPhase::Down, 0.75f, 0.50f, 100});
    CHECK(mapper.HasActiveContacts());
    REQUIRE(down.size() == 1);
    CHECK(down.front().type == MobileGestureActionType::PointerMove);
    const auto up = mapper.Handle({1, TouchPhase::Up, 0.75f, 0.50f, 800});
    REQUIRE(up.size() == 1);
    CHECK(up.front().type == MobileGestureActionType::PointerMove);
    CHECK_FALSE(mapper.HasActiveContacts());
    CHECK(Has(mapper.Handle({2, TouchPhase::Down, 0.75f, 0.50f, 850}), MobileGestureActionType::LeftButtonDown));
}

TEST_CASE("second and third contacts cannot turn an item drag into world gestures")
{
    MobileGestureMapper mapper;
    mapper.CaptureNextContact();
    mapper.Handle({1, TouchPhase::Down, 0.3f, 0.5f, 100});
    CHECK(mapper.Handle({2, TouchPhase::Down, 0.6f, 0.5f, 120}).empty());
    mapper.SetWorldGesturesEnabled(true);
    CHECK(mapper.Handle({3, TouchPhase::Down, 0.9f, 0.5f, 140}).empty());
    CHECK(mapper.Handle({1, TouchPhase::Move, 0.3f, 0.1f, 180}).empty());
    CHECK(mapper.Handle({2, TouchPhase::Move, 0.6f, 0.1f, 190}).empty());
    CHECK(mapper.Handle({3, TouchPhase::Up, 0.9f, 0.1f, 200}).empty());
    CHECK(mapper.Handle({2, TouchPhase::Up, 0.6f, 0.1f, 210}).empty());
    CHECK(mapper.Handle({1, TouchPhase::Up, 0.3f, 0.1f, 220}).empty());
    CHECK_FALSE(mapper.HasActiveContacts());
}

TEST_CASE("captured contact cancellation clears ownership and double tap history")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, 0.75f, 0.5f, 100});
    mapper.Handle({1, TouchPhase::Up, 0.75f, 0.5f, 150});
    mapper.CaptureNextContact();
    mapper.Handle({2, TouchPhase::Down, 0.75f, 0.5f, 200});
    CHECK(mapper.Handle({2, TouchPhase::Cancel, 0.75f, 0.5f, 220}).empty());
    CHECK_FALSE(mapper.HasActiveContacts());
    const auto next = mapper.Handle({3, TouchPhase::Down, 0.75f, 0.5f, 250});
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

TEST_CASE("jittery timestamps do not reinterpret half a pan as a pinch")
{
    for (unsigned gap : {1u, 24u, 83u, 640u})
    {
        MobileGestureMapper mapper;
        mapper.Handle({1, TouchPhase::Down, .2f, .5f, 1});
        mapper.Handle({2, TouchPhase::Down, .5f, .5f, 2});
        CHECK(mapper.Handle({1, TouchPhase::Move, .32f, .5f, 9}).empty());
        CHECK(Has(mapper.Handle({2, TouchPhase::Move, .62f, .5f, 9 + gap}), MobileGestureActionType::NextSkill));
        CHECK(mapper.Handle({2, TouchPhase::Move, .68f, .5f, 700}).empty());
        CHECK(mapper.Handle({2, TouchPhase::Move, .71f, .50f, 701 + gap}).empty());
        CHECK(Has(mapper.Handle({1, TouchPhase::Up, .42f, .5f, 1400}), MobileGestureActionType::NextSkill));
    }
}

TEST_CASE("focus loss cancels a completed cast before deferred release")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, .75f, .5f, 1});
    mapper.Handle({1, TouchPhase::Up, .75f, .5f, 60});
    mapper.Handle({2, TouchPhase::Down, .75f, .5f, 100});
    REQUIRE(Has(mapper.Handle({2, TouchPhase::Up, .75f, .5f, 140}), MobileGestureActionType::RightButtonDown));
    const auto cancel = mapper.CancelAll();
    CHECK(Has(cancel, MobileGestureActionType::CancelRightButton));
    CHECK_FALSE(Has(cancel, MobileGestureActionType::RightButtonUp));
    CHECK(mapper.FinishInputFrame().empty());
}

TEST_CASE("touch cancellation during an active cast emits CancelRightButton and leaves FinishInputFrame clean")
{
    MobileGestureMapper mapper;
    mapper.Handle({1, TouchPhase::Down, .75f, .5f, 1});
    mapper.Handle({1, TouchPhase::Up, .75f, .5f, 60});
    mapper.Handle({2, TouchPhase::Down, .75f, .5f, 100});
    REQUIRE(Has(mapper.Handle({2, TouchPhase::Up, .75f, .5f, 140}), MobileGestureActionType::RightButtonDown));

    REQUIRE(Has(mapper.Handle({3, TouchPhase::Down, .25f, .5f, 160}), MobileGestureActionType::LeftButtonDown));
    const auto cancel = mapper.Handle({3, TouchPhase::Cancel, .25f, .5f, 170});
    REQUIRE(cancel.size() == 2);
    CHECK(Has(cancel, MobileGestureActionType::CancelLeftButton));
    CHECK(Has(cancel, MobileGestureActionType::CancelRightButton));
    CHECK_FALSE(Has(cancel, MobileGestureActionType::RightButtonUp));
    const auto rightCancel = std::find_if(cancel.begin(), cancel.end(), [](const auto& action) {
        return action.type == MobileGestureActionType::CancelRightButton;
    });
    REQUIRE(rightCancel != cancel.end());
    CHECK(rightCancel->x == doctest::Approx(.75f));
    CHECK(rightCancel->y == doctest::Approx(.5f));
    CHECK(mapper.FinishInputFrame().empty());

    // Multi-contact cancel while a double-tap cast is held also cancels the cast once.
    mapper.Handle({4, TouchPhase::Down, .75f, .5f, 300});
    mapper.Handle({4, TouchPhase::Up, .75f, .5f, 350});
    mapper.Handle({5, TouchPhase::Down, .75f, .5f, 400});
    REQUIRE(Has(mapper.Handle({5, TouchPhase::Up, .75f, .5f, 440}), MobileGestureActionType::RightButtonDown));
    mapper.Handle({6, TouchPhase::Down, .25f, .5f, 460});
    mapper.Handle({7, TouchPhase::Down, .45f, .5f, 470});
    const auto multiCancel = mapper.Handle({7, TouchPhase::Cancel, .45f, .5f, 480});
    REQUIRE(multiCancel.size() == 1);
    CHECK(multiCancel.front().type == MobileGestureActionType::CancelRightButton);
    CHECK(mapper.FinishInputFrame().empty());
    CHECK(mapper.Handle({6, TouchPhase::Cancel, .25f, .5f, 490}).empty());
}
