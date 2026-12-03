#include <doctest.h>

#include "Network/Server/TravelQuoteCache.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <span>
#include <vector>

using Network::TravelQuotes::QuoteCache;
using Network::TravelQuotes::Requirements;

namespace
{
// C2 length, FA subtype 1, version 1, two sorted S6 warp indexes, level 240,
// followed by the server's quoted Zen already ready to compare with the wallet.
constexpr std::array<std::uint8_t, 24> Sample{
    0xC2, 0, 24, 0xFA, 1, 1, 2, 0,
    34, 0, 240, 0, 18, 0, 0, 0,
    48, 0, 240, 0, 18, 0, 0, 0,
};
}

TEST_CASE("travel uses the same reported unlock and exact ordinary wallet payment")
{
    QuoteCache cache;
    constexpr Requirements legacy{280, 45};
    REQUIRE(cache.Receive(Sample));
    for (const int warp : {34, 48})
    {
        const auto quote = cache.Resolve(warp, legacy);
        CHECK(quote.level == 240);
        CHECK(quote.zen == 18);
        CHECK_FALSE(quote.Meets(239, 18));
        CHECK_FALSE(quote.Meets(240, 17));
        CHECK(quote.Meets(240, 18));
        CHECK(quote.Meets(280, 18));
    }
}

TEST_CASE("travel retains legacy required level and expense without an active quote")
{
    QuoteCache cache;
    constexpr Requirements legacy{280, 45};
    CHECK_FALSE(cache.Resolve(34, legacy).Meets(240, 45));
    CHECK(cache.Resolve(34, legacy).Meets(280, 45));
    REQUIRE(cache.Receive(Sample));
    CHECK(cache.Resolve(34, legacy).Meets(240, 18));
    CHECK_FALSE(cache.Resolve(33, legacy).Meets(240, 45));
    cache.Reset();
    CHECK_FALSE(cache.Resolve(34, legacy).Meets(240, 45));
    CHECK(cache.Resolve(34, legacy).Meets(280, 45));
}

TEST_CASE("travel does not apply truncated, duplicate, unsigned overflow, or foreign packets")
{
    QuoteCache cache;
    const Requirements legacy{280, 45};
    REQUIRE(cache.Receive(Sample));
    for (std::size_t limit = 0; limit < Sample.size(); ++limit)
        CHECK_FALSE(cache.Receive(std::span{Sample}.first(limit)));

    auto invalid = Sample;
    invalid[4] = 0; // Existing merchant pricing subtype.
    CHECK_FALSE(cache.Receive(invalid));
    invalid = Sample;
    invalid[5] = 2; // Future version.
    CHECK_FALSE(cache.Receive(invalid));
    invalid = Sample;
    invalid[16] = 34; // Duplicate index.
    CHECK_FALSE(cache.Receive(invalid));
    invalid = Sample;
    invalid[15] = 0xFF; // Wallet cannot represent this price.
    CHECK_FALSE(cache.Receive(invalid));
    CHECK(cache.Resolve(34, legacy).Meets(240, 18));
}

TEST_CASE("production server travel bytes set the native wallet and level gates")
{
    const auto fixture = std::getenv("MU_SOLO_TRAVEL_QUOTE_FIXTURE");
    if (fixture == nullptr)
    {
        MESSAGE("Set MU_SOLO_TRAVEL_QUOTE_FIXTURE to run acceptance against actual server bytes.");
        return;
    }

    std::ifstream input(fixture, std::ios::binary);
    REQUIRE(input.good());
    const std::vector<std::uint8_t> packet{
        std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    QuoteCache cache;
    REQUIRE(cache.Receive(packet));
    for (const int warp : {34, 48})
    {
        const auto quote = cache.Resolve(warp, {280, 99999});
        CHECK(quote.level == 240);
        REQUIRE(quote.zen > 0);
        CHECK(quote.zen <= 56);
        CHECK_FALSE(quote.Meets(239, static_cast<std::uint32_t>(quote.zen)));
        CHECK_FALSE(quote.Meets(240, static_cast<std::uint32_t>(quote.zen - 1)));
        CHECK(quote.Meets(240, static_cast<std::uint32_t>(quote.zen)));
        CHECK(quote.Meets(280, static_cast<std::uint32_t>(quote.zen)));
    }
}
