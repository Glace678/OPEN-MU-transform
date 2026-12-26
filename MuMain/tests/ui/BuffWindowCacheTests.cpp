// Purpose: Verify CNewUIBuffWindow buff-order and tooltip caching equivalence and zero-alloc steady state.
// Entry points: Doctest cases for icon order equivalence, invalidation, tooltip lines, and allocation count.
// Collaborators: Exercises production UI::HUD::BuffOrderCache and UI::HUD::BuffTooltipCache directly.
// Invariant: Cached icon order and tooltip lines match legacy behavior with zero steady-state allocations.
#include <doctest.h>

#include "UI/NewUI/HUD/BuffWindowCache.h"

#include <atomic>
#include <cstdlib>
#include <list>
#include <map>
#include <new>
#include <string>
#include <vector>

namespace
{
std::atomic<bool>        g_countAllocs{false};
std::atomic<std::size_t> g_allocCount{0};

struct ScopedAllocCounter
{
    ScopedAllocCounter()
    {
        g_allocCount.store(0, std::memory_order_relaxed);
        g_countAllocs.store(true, std::memory_order_relaxed);
    }

    ~ScopedAllocCounter() { g_countAllocs.store(false, std::memory_order_relaxed); }

    std::size_t Count() const { return g_allocCount.load(std::memory_order_relaxed); }
};

eBuffClass ClassifyTestBuff(eBuffState state)
{
    switch (state)
    {
        case eDeBuff_Poison:
        case eDeBuff_Freeze:
        case eDeBuff_Stun:
        case eDeBuff_Sleep:
        case eDeBuff_Blind:
        case EFFECT_BLIND_IMPROVED:
        case eDeBuff_AttackDown:
        case eDeBuff_DefenseDown:
        case eDeBuff_BlowOfDestruction:
            return eBuffClass_DeBuff;
        case eBuffNone:
        case eBuff_Count:
            return eBuffClass_Count;
        default:
            return eBuffClass_Buff;
    }
}

// Reference implementation matching legacy CNewUIBuffWindow::BuffSort (push_front buffs, push_back debuffs).
std::vector<eBuffState> LegacyBuffSort(const std::map<eBuffState, DWORD>& buffMap)
{
    std::vector<eBuffState> keys;
    keys.reserve(buffMap.size());
    for (const auto& entry : buffMap)
    {
        keys.push_back(entry.first);
    }

    eBuffState top[eBuff_Count] = {};
    for (eBuffState buf : keys)
    {
        if (buf == eBuffNone || UI::HUD::IsDisabledRenderBuff(buf))
        {
            continue;
        }
        const eBuffState base = UI::HUD::NormalizeBuffState(buf);
        if (base <= eBuffNone || base >= eBuff_Count)
        {
            continue;
        }
        if (top[base] == eBuffNone || UI::HUD::BuffTier(buf) > UI::HUD::BuffTier(top[base]))
        {
            top[base] = buf;
        }
    }

    std::list<eBuffState> ordered;
    for (eBuffState buf : keys)
    {
        if (buf == eBuffNone || UI::HUD::IsDisabledRenderBuff(buf))
        {
            continue;
        }
        const eBuffState base = UI::HUD::NormalizeBuffState(buf);
        if (base <= eBuffNone || base >= eBuff_Count || buf != top[base])
        {
            continue;
        }
        const eBuffClass buffClass = ClassifyTestBuff(buf);
        if (buffClass == eBuffClass_Buff)
        {
            ordered.push_front(buf);
        }
        else if (buffClass == eBuffClass_DeBuff)
        {
            ordered.push_back(buf);
        }
    }

    return std::vector<eBuffState>(ordered.begin(), ordered.end());
}

struct VersionedBuffMap
{
    std::map<eBuffState, DWORD> entries;
    std::uint64_t               version = 0;

    void Register(eBuffState state)
    {
        if (entries.find(state) == entries.end())
        {
            entries.emplace(state, 1);
            ++version;
        }
    }

    void Unregister(eBuffState state)
    {
        auto it = entries.find(state);
        if (it != entries.end())
        {
            entries.erase(it);
            ++version;
        }
    }

    void Clear()
    {
        if (!entries.empty())
        {
            entries.clear();
            ++version;
        }
    }
};
}  // namespace

#if defined(__GNUC__) || defined(__clang__)
#define MU_TEST_NOINLINE __attribute__((noinline))
#else
#define MU_TEST_NOINLINE
#endif

MU_TEST_NOINLINE void* operator new(std::size_t size)
{
    if (g_countAllocs.load(std::memory_order_relaxed))
    {
        g_allocCount.fetch_add(1, std::memory_order_relaxed);
    }
    void* ptr = std::malloc(size == 0 ? 1 : size);
    if (ptr == nullptr)
    {
        throw std::bad_alloc();
    }
    return ptr;
}

MU_TEST_NOINLINE void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

MU_TEST_NOINLINE void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

TEST_CASE("BuffOrderCache preserves exact legacy icon ordering across tiers, debuffs, and disabled buffs")
{
    VersionedBuffMap heroBuffs;
    const eBuffState sampleBuffs[] = {
        eBuff_Attack,
        eBuff_Defense,
        eBuff_Life,
        EFFECT_GREATER_LIFE_ENHANCED,
        EFFECT_GREATER_LIFE_MASTERED,
        eBuff_SwellOfMagicPower,
        EFFECT_MAGIC_CIRCLE_IMPROVED,
        eBuff_AddCriticalDamage,
        EFFECT_GREATER_CRITICAL_DAMAGE_EXTENDED,
        eBuff_InfinityArrow,
        eDeBuff_Poison,
        eDeBuff_Freeze,
        eDeBuff_Blind,
        EFFECT_BLIND_IMPROVED,
        eDeBuff_FlameStrikeDamage,
        eDeBuff_Discharge_Stamina,
        eBuff_Berserker,
        EFFECT_BLESS,
        EFFECT_BLESS_IMPROVED,
    };
    for (eBuffState state : sampleBuffs)
    {
        heroBuffs.Register(state);
    }

    const int               heroMarker = 1;
    UI::HUD::BuffOrderCache cache;
    const bool              rebuilt =
        cache.Refresh(&heroMarker, heroBuffs.version, heroBuffs.entries, ClassifyTestBuff);
    CHECK(rebuilt);

    const std::vector<eBuffState> expected = LegacyBuffSort(heroBuffs.entries);
    REQUIRE(cache.SortedBuffs() == expected);
    CHECK(cache.SortedBuffs().size() == 11);

    // Highest tier wins for each normalized group; disabled debuffs are filtered out.
    CHECK(std::find(cache.SortedBuffs().begin(), cache.SortedBuffs().end(), EFFECT_GREATER_LIFE_MASTERED) !=
          cache.SortedBuffs().end());
    CHECK(std::find(cache.SortedBuffs().begin(), cache.SortedBuffs().end(), eBuff_Life) ==
          cache.SortedBuffs().end());
    CHECK(std::find(cache.SortedBuffs().begin(), cache.SortedBuffs().end(), EFFECT_BLIND_IMPROVED) !=
          cache.SortedBuffs().end());
    CHECK(std::find(cache.SortedBuffs().begin(), cache.SortedBuffs().end(), eDeBuff_FlameStrikeDamage) ==
          cache.SortedBuffs().end());
}

TEST_CASE("BuffOrderCache performs zero steady-state allocations and invalidates on mutation or hero switch")
{
    VersionedBuffMap heroA;
    heroA.Register(eBuff_Attack);
    heroA.Register(eBuff_Defense);
    heroA.Register(eDeBuff_Poison);

    VersionedBuffMap heroB;
    heroB.Register(eBuff_Berserker);

    int                     heroAObj = 1;
    int                     heroBObj = 2;
    UI::HUD::BuffOrderCache cache;

    REQUIRE(cache.Refresh(&heroAObj, heroA.version, heroA.entries, ClassifyTestBuff));

    {
        ScopedAllocCounter allocs;
        for (int frame = 0; frame < 300; ++frame)
        {
            // Simulate UpdateMouseEvent + RenderBuffStatus(ICON) + RenderBuffStatus(TOOLTIP).
            CHECK_FALSE(cache.Refresh(&heroAObj, heroA.version, heroA.entries, ClassifyTestBuff));
            CHECK_FALSE(cache.Refresh(&heroAObj, heroA.version, heroA.entries, ClassifyTestBuff));
            CHECK_FALSE(cache.Refresh(&heroAObj, heroA.version, heroA.entries, ClassifyTestBuff));
        }
        CHECK(allocs.Count() == 0);
    }

    // Adding a buff immediately invalidates and matches legacy order.
    heroA.Register(eBuff_Life);
    CHECK(cache.Refresh(&heroAObj, heroA.version, heroA.entries, ClassifyTestBuff));
    CHECK(cache.SortedBuffs() == LegacyBuffSort(heroA.entries));

    // Removing a buff immediately invalidates and matches legacy order.
    heroA.Unregister(eDeBuff_Poison);
    CHECK(cache.Refresh(&heroAObj, heroA.version, heroA.entries, ClassifyTestBuff));
    CHECK(cache.SortedBuffs() == LegacyBuffSort(heroA.entries));

    // Switching Hero pointer invalidates even if version numbers happen to coincide.
    heroB.version = heroA.version;
    CHECK(cache.Refresh(&heroBObj, heroB.version, heroB.entries, ClassifyTestBuff));
    CHECK(cache.SortedBuffs() == LegacyBuffSort(heroB.entries));

    // Null Hero clears cached buffs cleanly.
    CHECK(cache.Refresh(nullptr, 0, heroB.entries, ClassifyTestBuff));
    CHECK(cache.SortedBuffs().empty());
}

TEST_CASE("BuffTooltipCache reuses formatted lines with zero allocations and invalidates on tick or locale")
{
    constexpr int kColorBlue   = 1;
    constexpr int kColorWhite  = 0;
    constexpr int kColorPurple = 2;

    const char* const localeEn = "en";
    const char* const localeZh = "zh-CN";

    int                       buildCalls = 0;
    UI::HUD::BuffTooltipCache cache;

    const auto buildTooltip = [&](eBuffState buff, std::int64_t remainingSeconds, const char* locale) {
        return cache.Ensure(buff, remainingSeconds, locale, [&](UI::HUD::BuffTooltipCache& out) {
            ++buildCalls;
            const wchar_t* title = (locale == localeZh) ? L"攻击力提升" : L"Greater Damage";
            out.AppendLine(title, kColorBlue, 1);
            out.AppendLine(L"\n", kColorWhite, 0);
            out.AppendLine(L"Increases attack damage.", kColorWhite, 0);
            if (remainingSeconds >= 0)
            {
                std::wstring duration = L"Duration: " + std::to_wstring(remainingSeconds) + L"s";
                out.AppendLine(duration.c_str(), kColorPurple, 0);
            }
        });
    };

    REQUIRE(buildTooltip(eBuff_Attack, 120, localeEn));
    CHECK(buildCalls == 1);
    REQUIRE(cache.LineCount() == 4);
    CHECK(std::wstring(cache.Lines()[0].text) == L"Greater Damage");
    CHECK(cache.Lines()[0].color == kColorBlue);
    CHECK(cache.Lines()[0].bold == 1);
    CHECK(std::wstring(cache.Lines()[3].text) == L"Duration: 120s");
    CHECK(cache.Lines()[3].color == kColorPurple);

    // Steady-state hover across frames makes zero rebuilds and zero heap allocations.
    {
        ScopedAllocCounter allocs;
        for (int frame = 0; frame < 300; ++frame)
        {
            CHECK_FALSE(buildTooltip(eBuff_Attack, 120, localeEn));
        }
        CHECK(allocs.Count() == 0);
    }
    CHECK(buildCalls == 1);

    // Timer second tick invalidates immediately.
    CHECK(buildTooltip(eBuff_Attack, 119, localeEn));
    CHECK(buildCalls == 2);
    CHECK(std::wstring(cache.Lines()[3].text) == L"Duration: 119s");

    // 0 seconds remaining (active timer < 1m) is distinct from -1 (no timer).
    CHECK(buildTooltip(eBuff_Attack, 0, localeEn));
    CHECK(cache.LineCount() == 4);
    CHECK(buildTooltip(eBuff_Attack, -1, localeEn));
    CHECK(cache.LineCount() == 3);

    // Locale switch invalidates immediately.
    CHECK(buildTooltip(eBuff_Attack, -1, localeZh));
    CHECK(std::wstring(cache.Lines()[0].text) == L"攻击力提升");

    // Switching hovered buff invalidates immediately.
    CHECK(buildTooltip(eBuff_Defense, -1, localeZh));
    CHECK(buildCalls == 6);

    // Explicit invalidation forces rebuild on next hover.
    cache.Invalidate();
    CHECK_FALSE(cache.IsValid());
    CHECK(buildTooltip(eBuff_Defense, -1, localeZh));
    CHECK(buildCalls == 7);
}
