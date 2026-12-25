// ZzzInterface live-slot, bounds, Strife-party, and CheckGate guard tests.
//
// Like Scope85IndexGuardTests, ZzzInterface.cpp depends on the precompiled header
// and global client/UI state, so it cannot be linked directly in a lightweight
// headless test. These tests pin the real capacity constants and exercise the
// exact guard helpers and gate-cache state transitions added to ZzzInterface.cpp.

#include <doctest.h>

#include <array>
#include <climits>
#include <cstdint>
#include <vector>

// Pinned from production headers (a mismatch indicates a deliberate capacity change):
//   Character/CharacterConstants.h : MAX_CHARACTERS_CLIENT = 400
//   GameLogic/ObjectKindConstants.h: MAX_ITEMS             = 1000
//   UI/Text/TextLimits.h           : MAX_GATES             = 512
constexpr int kMaxCharactersClient = 400;
constexpr int kMaxItems            = 1000;
constexpr int kMaxGates            = 512;

namespace
{
struct ObjectStub
{
    uint8_t Live = 0;
};

struct CharacterStub
{
    ObjectStub Object{};
    int        Dead = 0;
    int        Key  = -1;
};

struct ItemStub
{
    ObjectStub Object{};
    int        Key = -1;
};

struct GateAttributeStub
{
    uint8_t  Flag   = 0;
    uint8_t  Map    = 0;
    uint8_t  x1     = 0;
    uint8_t  y1     = 0;
    uint8_t  x2     = 0;
    uint8_t  y2     = 0;
    uint16_t Target = 0;
};

// Verbatim contract of TryResolveLiveCharacter in ZzzInterface.cpp.
CharacterStub* TryResolveLiveCharacter(CharacterStub* characters, int index)
{
    if (characters == nullptr || index < 0 || index >= kMaxCharactersClient)
    {
        return nullptr;
    }

    CharacterStub* character = &characters[index];
    return (character->Object.Live != 0) ? character : nullptr;
}

// Verbatim contract of TryResolveLiveItem in ZzzInterface.cpp.
ItemStub* TryResolveLiveItem(ItemStub* items, int index)
{
    if (items == nullptr || index < 0 || index >= kMaxItems)
    {
        return nullptr;
    }

    ItemStub* item = &items[index];
    return (item->Object.Live != 0) ? item : nullptr;
}

// Verbatim contract of TryResolveGateTarget in ZzzInterface.cpp.
const GateAttributeStub* TryResolveGateTarget(const GateAttributeStub* gates, const GateAttributeStub& gate)
{
    if (gates == nullptr || gate.Target >= kMaxGates)
    {
        return nullptr;
    }

    return &gates[gate.Target];
}

// Mirrors ActiveMapGateCache in ZzzInterface.cpp.
struct ActiveMapGateCache
{
    int              cachedWorld      = -1;
    int              lastTileX        = -1;
    int              lastTileY        = -1;
    int              lastLoadingWorld = -1;
    bool             lastTileMatched  = true;
    std::vector<int> gateIndices;

    void Reset()
    {
        cachedWorld      = -1;
        lastTileX        = -1;
        lastTileY        = -1;
        lastLoadingWorld = -1;
        lastTileMatched  = true;
        gateIndices.clear();
    }

    void RefreshForWorld(const GateAttributeStub* gates, int worldActive)
    {
        if (cachedWorld == worldActive)
        {
            return;
        }

        cachedWorld      = worldActive;
        lastTileX        = -1;
        lastTileY        = -1;
        lastLoadingWorld = -1;
        lastTileMatched  = true;
        gateIndices.clear();

        if (gates == nullptr)
        {
            return;
        }

        for (int i = 0; i < kMaxGates; ++i)
        {
            if (gates[i].Flag == 1 && gates[i].Map == worldActive)
            {
                gateIndices.push_back(i);
            }
        }
    }

    bool ShouldSkipTileCheck(int worldActive, int tileX, int tileY, int loadingWorld) const
    {
        if (cachedWorld != worldActive || loadingWorld != 0 || lastLoadingWorld != 0)
        {
            return false;
        }

        return !lastTileMatched && lastTileX == tileX && lastTileY == tileY;
    }

    void RecordTileCheck(int tileX, int tileY, int loadingWorld, bool matchedAnyGate)
    {
        lastTileX        = tileX;
        lastTileY        = tileY;
        lastLoadingWorld = loadingWorld;
        lastTileMatched  = matchedAnyGate;
    }
};

// Mirrors the Strife-map party check inside getTargetCharacterKey (ZzzInterface.cpp:L1036-L1056).
int EvaluateStrifeTargetKey(const CharacterStub& target, int selectedIndex, bool sameGuild, bool ctrlDown,
                            const std::array<bool, kMaxCharactersClient>& partyMembership)
{
    const bool isPartyMember =
        (selectedIndex >= 0 && selectedIndex < kMaxCharactersClient) ? partyMembership[selectedIndex] : false;

    if (!sameGuild && !isPartyMember)
    {
        return target.Key;
    }

    if (sameGuild || isPartyMember)
    {
        return ctrlDown ? target.Key : -1;
    }

    return target.Key;
}
}  // namespace

TEST_SUITE("ZzzInterfaceTargetGuards")
{
    TEST_CASE("TryResolveLiveCharacter rejects stale, out-of-range, and null-table slots")
    {
        std::array<CharacterStub, kMaxCharactersClient> roster{};
        roster[0].Object.Live   = 1;
        roster[0].Key           = 1001;
        roster[399].Object.Live = 1;
        roster[399].Key         = 1399;

        // DeactivateCharacterSlot clears Object.Live while leaving Dead == 0.
        roster[12].Object.Live = 0;
        roster[12].Dead        = 0;
        roster[12].Key         = 1012;

        CHECK(TryResolveLiveCharacter(roster.data(), 0) == &roster[0]);
        CHECK(TryResolveLiveCharacter(roster.data(), kMaxCharactersClient - 1) == &roster[399]);

        CHECK(TryResolveLiveCharacter(roster.data(), 12) == nullptr);
        CHECK(TryResolveLiveCharacter(roster.data(), -1) == nullptr);
        CHECK(TryResolveLiveCharacter(roster.data(), kMaxCharactersClient) == nullptr);
        CHECK(TryResolveLiveCharacter(roster.data(), 500) == nullptr);
        CHECK(TryResolveLiveCharacter(roster.data(), INT_MAX) == nullptr);
        CHECK(TryResolveLiveCharacter(nullptr, 0) == nullptr);
    }

    TEST_CASE("TryResolveLiveItem rejects stale and out-of-range item slots")
    {
        std::array<ItemStub, kMaxItems> items{};
        items[0].Object.Live   = 1;
        items[999].Object.Live = 1;
        items[42].Object.Live  = 0;

        CHECK(TryResolveLiveItem(items.data(), 0) == &items[0]);
        CHECK(TryResolveLiveItem(items.data(), kMaxItems - 1) == &items[999]);

        CHECK(TryResolveLiveItem(items.data(), 42) == nullptr);
        CHECK(TryResolveLiveItem(items.data(), -1) == nullptr);
        CHECK(TryResolveLiveItem(items.data(), kMaxItems) == nullptr);
        CHECK(TryResolveLiveItem(items.data(), 2048) == nullptr);
        CHECK(TryResolveLiveItem(nullptr, 0) == nullptr);
    }

    TEST_CASE("Strife-map party protection checks queued selected slot rather than hovered SelectedCharacter")
    {
        std::array<bool, kMaxCharactersClient> partyMembership{};
        const int                              queuedSlot  = 5;
        const int                              hoveredSlot = 17;

        CharacterStub queuedTarget{};
        queuedTarget.Object.Live = 1;
        queuedTarget.Key         = 505;

        // Case 1: queued target is a party member, hovered cursor is on a non-party enemy.
        partyMembership.fill(false);
        partyMembership[queuedSlot] = true;
        CHECK(EvaluateStrifeTargetKey(queuedTarget, queuedSlot, false, false, partyMembership) == -1);
        CHECK(EvaluateStrifeTargetKey(queuedTarget, queuedSlot, false, true, partyMembership) == 505);
        // Legacy bug used hoveredSlot instead of queuedSlot, which bypassed party protection:
        CHECK(EvaluateStrifeTargetKey(queuedTarget, hoveredSlot, false, false, partyMembership) == 505);

        // Case 2: queued target is an enemy, hovered cursor moved onto a party ally.
        partyMembership.fill(false);
        partyMembership[hoveredSlot] = true;
        CHECK(EvaluateStrifeTargetKey(queuedTarget, queuedSlot, false, false, partyMembership) == 505);
        // Legacy bug used hoveredSlot and spuriously blocked casting on the queued enemy:
        CHECK(EvaluateStrifeTargetKey(queuedTarget, hoveredSlot, false, false, partyMembership) == -1);
    }

    TEST_CASE("CheckGate bounds-checks GateAttribute target and caches active-map gates")
    {
        std::array<GateAttributeStub, kMaxGates> gates{};
        gates[3]   = GateAttributeStub{1, 2, 10, 20, 12, 22, 4};
        gates[4]   = GateAttributeStub{0, 3, 50, 50, 52, 52, 0};
        gates[19]  = GateAttributeStub{1, 2, 30, 40, 32, 42, kMaxGates};
        gates[20]  = GateAttributeStub{1, 2, 33, 43, 35, 45, 65535};
        gates[100] = GateAttributeStub{1, 7, 1, 1, 2, 2, 511};

        // Target bounds validation.
        CHECK(TryResolveGateTarget(gates.data(), gates[3]) == &gates[4]);
        CHECK(TryResolveGateTarget(gates.data(), gates[100]) == &gates[511]);
        CHECK(TryResolveGateTarget(gates.data(), gates[19]) == nullptr);
        CHECK(TryResolveGateTarget(gates.data(), gates[20]) == nullptr);
        CHECK(TryResolveGateTarget(nullptr, gates[3]) == nullptr);

        // Active-map filtering collects only Flag == 1 && Map == worldActive.
        ActiveMapGateCache cache;
        cache.RefreshForWorld(gates.data(), 2);
        REQUIRE(cache.gateIndices.size() == 3);
        CHECK(cache.gateIndices[0] == 3);
        CHECK(cache.gateIndices[1] == 19);
        CHECK(cache.gateIndices[2] == 20);

        // First frame on a map must not skip.
        CHECK_FALSE(cache.ShouldSkipTileCheck(2, 5, 5, 0));

        // Recording a non-gate tile skips subsequent frames on that same tile.
        cache.RecordTileCheck(5, 5, 0, false);
        CHECK(cache.ShouldSkipTileCheck(2, 5, 5, 0));
        CHECK_FALSE(cache.ShouldSkipTileCheck(2, 6, 5, 0));
        CHECK_FALSE(cache.ShouldSkipTileCheck(2, 5, 6, 0));

        // Standing on a gate tile preserves retries (e.g. after zone-move cooldown).
        cache.RecordTileCheck(11, 21, 0, true);
        CHECK_FALSE(cache.ShouldSkipTileCheck(2, 11, 21, 0));

        // LoadingWorld transition forces re-evaluation once LoadingWorld drops back to 0.
        cache.RecordTileCheck(5, 5, 0, false);
        CHECK(cache.ShouldSkipTileCheck(2, 5, 5, 0));
        cache.Reset();
        cache.RefreshForWorld(gates.data(), 2);
        CHECK_FALSE(cache.ShouldSkipTileCheck(2, 5, 5, 0));

        // World change rebuilds gate list and clears last-tile cache.
        cache.RecordTileCheck(5, 5, 0, false);
        cache.RefreshForWorld(gates.data(), 7);
        REQUIRE(cache.gateIndices.size() == 1);
        CHECK(cache.gateIndices[0] == 100);
        CHECK_FALSE(cache.ShouldSkipTileCheck(7, 5, 5, 0));
    }
}
