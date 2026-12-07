// Purpose: verify flat dispatch ownership, isolation and lookup cost.
// Entry points: the map-index doctest cases and their microbenchmark.
// Collaborators: MapWorldIndex and the production ENUM_WORLD layout.
// Invariant: the measured implementations answer identical world queries.
#include "doctest.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <list>
#include <memory>
#include <span>
#include <vector>

#include "Render/Terrain/TerrainConstants.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/MapWorldIndex.h"

namespace
{
struct StubMap
{
    int marker;
    std::vector<ENUM_WORLD> worlds;
};

using Registry = World::Maps::MapWorldIndex<StubMap, NUM_WD>;

std::shared_ptr<StubMap> Register(Registry& registry, int marker, std::initializer_list<ENUM_WORLD> worlds)
{
    auto map = std::make_shared<StubMap>(StubMap{marker, worlds});
    REQUIRE(registry.Register(map, std::span<const ENUM_WORLD>{map->worlds}));
    return map;
}

class LegacyIndex
{
public:
    void Register(const std::shared_ptr<StubMap>& map) { _maps.push_back(map); }

    int Lookup(ENUM_WORLD world) const noexcept
    {
        for (const auto& entry : _maps)
        {
            const std::weak_ptr<StubMap> map = entry;
            if (map.expired())
                continue;
            if (IsCurrentWorld(*map.lock(), world))
                return map.lock()->marker;
        }
        return 0;
    }

private:
    static bool IsCurrentWorld(const StubMap& map, ENUM_WORLD world) noexcept
    {
        return std::find(map.worlds.begin(), map.worlds.end(), world) != map.worlds.end();
    }

    std::list<std::shared_ptr<StubMap>> _maps;
};

struct Measurement
{
    int checksum;
    double seconds;
};

template<class Lookup>
Measurement TimeQueries(std::span<const ENUM_WORLD> queries, const Lookup& lookup)
{
    const auto start = std::chrono::steady_clock::now();
    int checksum = 0;
    for (const auto world : queries)
        checksum += lookup(world);

    const auto elapsed = std::chrono::steady_clock::now() - start;
    return {checksum, std::chrono::duration<double>(elapsed).count()};
}
}

TEST_CASE("flat world registry visits exactly one active map")
{
    Registry registry;
    const auto raklion = Register(registry, 1, {WD_57ICECITY, WD_58ICECITY_BOSS});
    const auto santa = Register(registry, 2, {WD_62SANTA_TOWN});
    const auto blocked = std::make_shared<StubMap>(StubMap{3, {WD_64DUELARENA, WD_57ICECITY}});
    CHECK_FALSE(registry.Register(blocked, std::span<const ENUM_WORLD>{blocked->worlds}));

    for (int world = 0; world < NUM_WD; ++world)
    {
        const auto* handler = registry.Find(world);
        if (world == WD_57ICECITY || world == WD_58ICECITY_BOSS)
            CHECK(handler == raklion.get());
        else if (world == WD_62SANTA_TOWN)
            CHECK(handler == santa.get());
        else
            CHECK(handler == nullptr);
    }

    CHECK(registry.Find(-1) == nullptr);
    CHECK(registry.Find(NUM_WD) == nullptr);
    CHECK(registry.Find(100000) == nullptr);
    CHECK(raklion.use_count() == 2);
    CHECK(santa.use_count() == 2);
    registry.Unregister(WD_58ICECITY_BOSS);
    CHECK(registry.Find(WD_57ICECITY) == nullptr);
    CHECK(registry.Find(WD_58ICECITY_BOSS) == nullptr);
    CHECK(registry.Find(WD_62SANTA_TOWN) == santa.get());
    CHECK(raklion.use_count() == 1);
    registry.Clear();
    CHECK(registry.Find(WD_62SANTA_TOWN) == nullptr);
    CHECK(santa.use_count() == 1);
}

TEST_CASE("flat world index outpaces legacy weak dispatch")
{
    constexpr std::array worlds{WD_57ICECITY, WD_62SANTA_TOWN, WD_63PK_FIELD, WD_64DUELARENA,
                                WD_65DOPPLEGANGER1, WD_66DOPPLEGANGER2, WD_67DOPPLEGANGER3,
                                WD_68DOPPLEGANGER4, WD_69EMPIREGUARDIAN1, WD_70EMPIREGUARDIAN2,
                                WD_71EMPIREGUARDIAN3, WD_72EMPIREGUARDIAN4, WD_79UNITEDMARKETPLACE,
                                WD_80KARUTAN1};
    Registry registry;
    LegacyIndex legacy;
    int marker = 1;
    for (const auto world : worlds)
        legacy.Register(Register(registry, marker++, {world}));

    constexpr std::size_t QueryCount = 100000;
    std::vector<ENUM_WORLD> queries;
    queries.reserve(QueryCount);
    std::uint32_t state = 17;
    for (std::size_t i = 0; i < QueryCount; ++i)
    {
        state = state * 1664525u + 1013904223u;
        queries.push_back(static_cast<ENUM_WORLD>((state >> 8) % NUM_WD));
    }

    const auto old = TimeQueries(queries, [&legacy](ENUM_WORLD world) { return legacy.Lookup(world); });
    const auto flat = TimeQueries(queries, [&registry](ENUM_WORLD world) {
        const auto* map = registry.Find(world);
        return map ? map->marker : 0;
    });
    CHECK(flat.checksum == old.checksum);
    REQUIRE(flat.seconds > 0.0);
    const auto speedup = old.seconds / flat.seconds;
    std::cout << "world-index: " << queries.size() << " lookups, legacy " << old.seconds * 1000.0
              << " ms, flat " << flat.seconds * 1000.0 << " ms, " << speedup << "x\n";
#ifdef NDEBUG
    CHECK(speedup >= 10.0);
#endif
}
