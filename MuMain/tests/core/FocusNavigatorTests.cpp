#include <doctest.h>

#include "Core/Input/FocusNavigator.h"

#include <limits>

using namespace Core::Input;

namespace
{
struct Owner
{};
}

TEST_CASE("FocusRegistry registers valid nodes once per frame")
{
    FocusRegistry registry;
    Owner         owner;

    CHECK_FALSE(registry.Register(&owner, 1, 0, 0, 10, 10));
    registry.BeginFrame();
    CHECK(registry.Register(&owner, 1, 0, 0, 10, 10));
    CHECK(registry.Register(&owner, 1, 20, 30, 40, 50));
    CHECK_FALSE(registry.Register(nullptr, 2, 0, 0, 10, 10));
    CHECK_FALSE(registry.Register(&owner, 2, 0, 0, 0, 10));
    CHECK_FALSE(registry.Register(&owner, 3, 0, 0, 10, 10, false));
    CHECK_FALSE(registry.Register(&owner, 4, std::numeric_limits<float>::quiet_NaN(), 0, 10, 10));
    registry.EndFrame();

    REQUIRE(registry.Size() == 1);
    const auto current = registry.Current();
    REQUIRE(current.has_value());
    CHECK(current->owner == reinterpret_cast<std::uintptr_t>(&owner));
    CHECK(current->id == 1);
    CHECK(current->centerX == doctest::Approx(40.0f));
    CHECK(current->centerY == doctest::Approx(55.0f));
}

TEST_CASE("FocusRegistry navigates by direction and geometric proximity")
{
    FocusRegistry registry;
    Owner         center;
    Owner         nearRight;
    Owner         diagonalRight;
    Owner         below;
    Owner         left;

    registry.BeginFrame();
    registry.Register(&center, 0, 95, 95, 10, 10);
    registry.Register(&nearRight, 0, 145, 95, 10, 10);
    registry.Register(&diagonalRight, 0, 105, 155, 10, 10);
    registry.Register(&below, 0, 95, 145, 10, 10);
    registry.Register(&left, 0, 45, 95, 10, 10);
    registry.EndFrame();

    REQUIRE(registry.SetCurrent(&center, 0));
    CHECK(registry.Move(FocusDirection::Right));
    REQUIRE(registry.Current().has_value());
    CHECK(registry.Current()->owner == reinterpret_cast<std::uintptr_t>(&nearRight));

    REQUIRE(registry.SetCurrent(&center, 0));
    CHECK(registry.Move(FocusDirection::Down));
    CHECK(registry.Current()->owner == reinterpret_cast<std::uintptr_t>(&below));

    REQUIRE(registry.SetCurrent(&center, 0));
    CHECK(registry.Move(FocusDirection::Left));
    CHECK(registry.Current()->owner == reinterpret_cast<std::uintptr_t>(&left));
    CHECK_FALSE(registry.Move(FocusDirection::Left));
}

TEST_CASE("FocusRegistry preserves identity when registration order changes")
{
    FocusRegistry registry;
    Owner         first;
    Owner         second;

    registry.BeginFrame();
    registry.Register(&first, 10, 0, 0, 10, 10);
    registry.Register(&second, 20, 100, 0, 10, 10);
    registry.EndFrame();
    REQUIRE(registry.SetCurrent(&second, 20));

    registry.BeginFrame();
    registry.Register(&second, 20, 110, 0, 10, 10);
    registry.Register(&first, 10, 0, 0, 10, 10);
    registry.EndFrame();

    REQUIRE(registry.Current().has_value());
    CHECK(registry.Current()->owner == reinterpret_cast<std::uintptr_t>(&second));
    CHECK(registry.Current()->id == 20);
    CHECK(registry.Current()->centerX == doctest::Approx(115.0f));
}

TEST_CASE("FocusRegistry falls back near the vanished node")
{
    FocusRegistry registry;
    Owner         vanished;
    Owner         near;
    Owner         far;

    registry.BeginFrame();
    registry.Register(&vanished, 1, 90, 90, 20, 20);
    registry.EndFrame();
    REQUIRE(registry.SetCurrent(&vanished, 1));

    registry.BeginFrame();
    registry.Register(&far, 3, 300, 300, 20, 20);
    registry.Register(&near, 2, 110, 100, 20, 20);
    registry.EndFrame();

    REQUIRE(registry.Current().has_value());
    CHECK(registry.Current()->owner == reinterpret_cast<std::uintptr_t>(&near));

    registry.BeginFrame();
    registry.EndFrame();
    CHECK_FALSE(registry.Current().has_value());
}

TEST_CASE("FocusRegistry can seed focus from the pointer position")
{
    FocusRegistry registry;
    Owner         first;
    Owner         second;

    registry.BeginFrame();
    registry.Register(&first, 1, 0, 0, 20, 20);
    registry.Register(&second, 2, 200, 200, 20, 20);
    registry.EndFrame(205, 205);

    REQUIRE(registry.Current().has_value());
    CHECK(registry.Current()->owner == reinterpret_cast<std::uintptr_t>(&second));
    CHECK_FALSE(registry.SetCurrent(&first, 99));
    CHECK(registry.SelectNearest(5, 5));
    CHECK(registry.Current()->owner == reinterpret_cast<std::uintptr_t>(&first));

    registry.Clear();
    CHECK(registry.Size() == 0);
    CHECK_FALSE(registry.Current().has_value());
}

TEST_CASE("FocusRegistry accepts a registered UI focus request during frame collection")
{
    FocusRegistry registry;
    Owner owner;
    registry.BeginFrame();
    registry.Register(&owner, 1, 0, 0, 20, 20);
    registry.EndFrame();

    registry.BeginFrame();
    registry.Register(&owner, 1, 0, 0, 20, 20);
    registry.Register(&owner, 2, 100, 0, 20, 20);
    CHECK(registry.SetCurrent(&owner, 2));
    registry.EndFrame(5, 5);
    REQUIRE(registry.Current().has_value());
    CHECK(registry.Current()->id == 2);
}

TEST_CASE("FocusRegistry honors an explicit modal default instead of the pointer fallback")
{
    FocusRegistry registry;
    Owner modal;
    registry.BeginFrame();
    registry.Register(&modal, 1, 0, 0, 20, 20);
    registry.Register(&modal, 2, 100, 0, 20, 20);
    CHECK(registry.SetCurrent(&modal, 2));
    CHECK_FALSE(registry.Move(FocusDirection::Left));
    CHECK_FALSE(registry.SelectNearest(5, 5));
    registry.EndFrame(5, 5);
    REQUIRE(registry.Current().has_value());
    CHECK(registry.Current()->id == 2);

    REQUIRE(registry.Move(FocusDirection::Left));
    registry.BeginFrame();
    registry.Register(&modal, 1, 0, 0, 20, 20);
    registry.Register(&modal, 2, 100, 0, 20, 20);
    registry.EndFrame(105, 5);
    REQUIRE(registry.Current().has_value());
    CHECK(registry.Current()->id == 1);
}

TEST_CASE("FocusRegistry collection requests cannot select absent or disabled controls")
{
    FocusRegistry registry;
    Owner owner;
    registry.BeginFrame();
    registry.Register(&owner, 1, 0, 0, 20, 20);
    registry.EndFrame();

    registry.BeginFrame();
    CHECK_FALSE(registry.SetCurrent(&owner, 1));
    CHECK_FALSE(registry.Register(&owner, 1, 0, 0, 20, 20, false));
    CHECK_FALSE(registry.SetCurrent(&owner, 1));
    CHECK_FALSE(registry.SetCurrent(nullptr, 1));
    registry.Register(&owner, 2, 100, 0, 20, 20);
    CHECK(registry.SetCurrent(&owner, 2));
    registry.EndFrame();
    REQUIRE(registry.Current().has_value());
    CHECK(registry.Current()->id == 2);
}

TEST_CASE("FocusRegistry accumulates horizontal adjustment while focused on the same slider")
{
    FocusRegistry registry;
    Owner         dialog;

    registry.BeginFrame();
    registry.Register(&dialog, 1, 10, 10, 80, 20, true, true);
    registry.Register(&dialog, 2, 10, 60, 80, 20);
    registry.EndFrame();
    REQUIRE(registry.SetCurrent(&dialog, 1));

    CHECK_FALSE(registry.Move(FocusDirection::Right));
    CHECK_FALSE(registry.Move(FocusDirection::Right));
    CHECK_FALSE(registry.Move(FocusDirection::Left));
    CHECK(registry.SetCurrent(&dialog, 1));
    CHECK(registry.SelectNearest(50, 20));
    CHECK(registry.TakeHorizontalAdjustment(&dialog, 1) == 1);
    CHECK(registry.TakeHorizontalAdjustment(&dialog, 1) == 0);
}

TEST_CASE("FocusRegistry clears horizontal adjustment when focus changes or frame empties")
{
    FocusRegistry registry;
    Owner         dialog;

    const auto setupDialog = [&]() {
        registry.BeginFrame();
        registry.Register(&dialog, 1, 10, 10, 80, 20, true, true);
        registry.Register(&dialog, 2, 10, 60, 80, 20);
        registry.EndFrame();
        REQUIRE(registry.SetCurrent(&dialog, 1));
    };

    SUBCASE("Move to another control clears pending adjustment")
    {
        setupDialog();
        CHECK_FALSE(registry.Move(FocusDirection::Right));
        REQUIRE(registry.Move(FocusDirection::Down));
        CHECK(registry.Current()->id == 2);
        CHECK(registry.TakeHorizontalAdjustment(&dialog, 1) == 0);
    }

    SUBCASE("SetCurrent to another control clears pending adjustment")
    {
        setupDialog();
        CHECK_FALSE(registry.Move(FocusDirection::Right));
        REQUIRE(registry.SetCurrent(&dialog, 2));
        CHECK(registry.TakeHorizontalAdjustment(&dialog, 1) == 0);
    }

    SUBCASE("SelectNearest to another control clears pending adjustment")
    {
        setupDialog();
        CHECK_FALSE(registry.Move(FocusDirection::Right));
        REQUIRE(registry.SelectNearest(50, 70));
        CHECK(registry.Current()->id == 2);
        CHECK(registry.TakeHorizontalAdjustment(&dialog, 1) == 0);
    }

    SUBCASE("Empty frame clears pending adjustment")
    {
        setupDialog();
        CHECK_FALSE(registry.Move(FocusDirection::Right));
        registry.BeginFrame();
        registry.EndFrame();
        CHECK_FALSE(registry.Current().has_value());
        CHECK(registry.TakeHorizontalAdjustment(&dialog, 1) == 0);
    }

    SUBCASE("EndFrame fallback to another control clears pending adjustment")
    {
        setupDialog();
        CHECK_FALSE(registry.Move(FocusDirection::Right));
        registry.BeginFrame();
        registry.Register(&dialog, 2, 10, 60, 80, 20);
        registry.EndFrame();
        REQUIRE(registry.Current().has_value());
        CHECK(registry.Current()->id == 2);
        CHECK(registry.TakeHorizontalAdjustment(&dialog, 1) == 0);
    }
}
