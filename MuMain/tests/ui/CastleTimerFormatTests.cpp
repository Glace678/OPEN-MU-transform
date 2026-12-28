// Purpose: Verify shared Blood Castle and Chaos Castle countdown formatting and imminence checks.
// Entry points: doctest TEST_CASE suite registered in tests/ui/CMakeLists.txt.
// Collaborators: SEASON3B::FormatCastleCountdown in UI/NewUI/Events/CastleTimerFormat.h.
// Invariant: Matches legacy leading-space formatting, zero padding, sub-second modulo, and <5 minute threshold.
#include <doctest.h>

#include <cwchar>
#include <iterator>
#include <string>

#include "UI/NewUI/Events/CastleTimerFormat.h"

namespace
{
std::wstring LegacyFormatReference(int timeSeconds, double worldTime)
{
    wchar_t   expected[256] = {};
    const int legacyMinute  = timeSeconds / 60;
    std::swprintf(expected, std::size(expected), L" %.2d:%.2d:%.2d", legacyMinute, timeSeconds % 60,
                  static_cast<int>(worldTime) % 60);
    return expected;
}
}  // namespace

TEST_CASE("FormatCastleCountdown formats boundary times with leading space and imminence threshold")
{
    struct Case
    {
        int          timeSeconds;
        double       worldTime;
        const wchar_t* expectedText;
        bool         expectedImminent;
    };

    const Case cases[] = {
        {0, 0.0, L" 00:00:00", true},
        {59, 0.9, L" 00:59:00", true},
        {299, 59.9, L" 04:59:59", true},
        {300, 60.0, L" 05:00:00", false},
        {301, 125.75, L" 05:01:05", false},
        {3600, 42.25, L" 60:00:42", false},
        {60000, 119.99, L" 1000:00:59", false},
    };

    for (const auto& tc : cases)
    {
        wchar_t    actual[256] = {};
        const bool isImminent  = SEASON3B::FormatCastleCountdown(actual, tc.timeSeconds, tc.worldTime);
        CHECK(std::wstring(actual) == std::wstring(tc.expectedText));
        CHECK(actual[0] == L' ');
        CHECK(isImminent == tc.expectedImminent);
    }
}

TEST_CASE("FormatCastleCountdown matches legacy swprintf output on negative and large inputs")
{
    const int    timeInputs[]      = {-300, -61, -60, -59, -1, 0, 59, 299, 300, 3600, 359999};
    const double worldTimeInputs[] = {-125.75, -1.5, 0.0, 0.4, 59.9, 60.0, 125.75, 10000.9};

    for (const int timeSeconds : timeInputs)
    {
        for (const double worldTime : worldTimeInputs)
        {
            wchar_t    actual[256] = {};
            const bool isImminent  = SEASON3B::FormatCastleCountdown(actual, timeSeconds, worldTime);
            CHECK(std::wstring(actual) == LegacyFormatReference(timeSeconds, worldTime));
            CHECK(isImminent == ((timeSeconds / 60) < 5));
        }
    }
}
