// Purpose: Cache sorted HUD buff icons and formatted hover tooltip lines for CNewUIBuffWindow.
// Entry points: NormalizeBuffState, BuffTier, IsDisabledRenderBuff, BuffOrderCache, BuffTooltipCache.
// Collaborators: Consumed by CNewUIBuffWindow and verified by BuffWindowCacheTests.
// Invariant: Steady-state hits perform zero heap allocations and preserve exact legacy icon order.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <vector>

#include "Core/Enums/GlobalEnums_Late1.h"

namespace UI::HUD
{
inline eBuffState NormalizeBuffState(eBuffState raw) noexcept
{
    switch (raw)
    {
        case EFFECT_GREATER_LIFE_ENHANCED:
        case EFFECT_GREATER_LIFE_MASTERED:
            return eBuff_Life;
        case EFFECT_MAGIC_CIRCLE_IMPROVED:
        case EFFECT_MAGIC_CIRCLE_ENHANCED:
            return eBuff_SwellOfMagicPower;
        case EFFECT_GREATER_CRITICAL_DAMAGE_MASTERED:
        case EFFECT_GREATER_CRITICAL_DAMAGE_EXTENDED:
            return eBuff_AddCriticalDamage;
        case EFFECT_INFINITY_ARROW_IMPROVED:
            return eBuff_InfinityArrow;
        case EFFECT_BLIND_IMPROVED:
            return eDeBuff_Blind;
        case EFFECT_POISON_ARROW_IMPROVED:
            return EFFECT_POISON_ARROW;
        case EFFECT_BLESS_IMPROVED:
            return EFFECT_BLESS;
        case EFFECT_IRON_DEFENSE_IMPROVED:
            return EFFECT_IRON_DEFENSE;
        case EFFECT_BLOOD_HOWLING_IMPROVED:
            return EFFECT_BLOOD_HOWLING;
        default:
            return raw;
    }
}

inline int BuffTier(eBuffState buf) noexcept
{
    switch (buf)
    {
        case EFFECT_GREATER_LIFE_ENHANCED:
        case EFFECT_MAGIC_CIRCLE_IMPROVED:
        case EFFECT_GREATER_CRITICAL_DAMAGE_EXTENDED:
        case EFFECT_INFINITY_ARROW_IMPROVED:
        case EFFECT_BLIND_IMPROVED:
        case EFFECT_POISON_ARROW_IMPROVED:
        case EFFECT_BLESS_IMPROVED:
        case EFFECT_IRON_DEFENSE_IMPROVED:
        case EFFECT_BLOOD_HOWLING_IMPROVED:
            return 1;
        case EFFECT_GREATER_LIFE_MASTERED:
        case EFFECT_MAGIC_CIRCLE_ENHANCED:
        case EFFECT_GREATER_CRITICAL_DAMAGE_MASTERED:
            return 2;
        default:
            return 0;
    }
}

inline bool IsDisabledRenderBuff(eBuffState buffState) noexcept
{
    switch (buffState)
    {
#ifdef PBG_ADD_PKSYSTEM_INGAMESHOP
        case eDeBuff_MoveCommandWin:
#endif  // PBG_ADD_PKSYSTEM_INGAMESHOP
        case eDeBuff_FlameStrikeDamage:
        case eDeBuff_GiganticStormDamage:
        case eDeBuff_LightningShockDamage:
        case eDeBuff_Discharge_Stamina:
            return true;
        default:
            return false;
    }
}

class BuffOrderCache
{
public:
    // Rebuilds sorted buffs only when (heroKey, buffVersion) changes.
    // Returns true if the cache was rebuilt, false on a steady-state hit.
    template <typename MapType, typename ClassLookup>
    bool Refresh(const void* heroKey, std::uint64_t buffVersion, const MapType& buffMap, ClassLookup&& isBuffClass)
    {
        if (heroKey == nullptr)
        {
            const bool hadEntries = m_valid || !m_sortedBuffs.empty();
            Clear();
            return hadEntries;
        }
        if (m_valid && m_cachedHero == heroKey && m_cachedVersion == buffVersion)
        {
            return false;
        }

        Rebuild(buffMap, isBuffClass);
        m_cachedHero    = heroKey;
        m_cachedVersion = buffVersion;
        m_valid         = true;
        return true;
    }

    void Clear() noexcept
    {
        m_sortedBuffs.clear();
        m_cachedHero    = nullptr;
        m_cachedVersion = 0;
        m_valid         = false;
    }

    const void*                    CachedHero() const noexcept { return m_cachedHero; }
    const std::vector<eBuffState>& SortedBuffs() const noexcept { return m_sortedBuffs; }

private:
    template <typename MapType, typename ClassLookup>
    void Rebuild(const MapType& buffMap, ClassLookup&& isBuffClass)
    {
        m_sortedBuffs.clear();

        std::array<eBuffState, eBuff_Count> top{};
        for (const auto& entry : buffMap)
        {
            const eBuffState buf = entry.first;
            if (buf == eBuffNone || IsDisabledRenderBuff(buf))
            {
                continue;
            }
            const eBuffState base = NormalizeBuffState(buf);
            if (base <= eBuffNone || base >= eBuff_Count)
            {
                continue;
            }
            if (top[base] == eBuffNone || BuffTier(buf) > BuffTier(top[base]))
            {
                top[base] = buf;
            }
        }

        std::array<eBuffState, eBuff_Count> debuffs{};
        std::size_t                         debuffCount = 0;
        for (const auto& entry : buffMap)
        {
            const eBuffState buf = entry.first;
            if (buf == eBuffNone || IsDisabledRenderBuff(buf))
            {
                continue;
            }
            const eBuffState base = NormalizeBuffState(buf);
            if (base <= eBuffNone || base >= eBuff_Count || buf != top[base])
            {
                continue;
            }

            const eBuffClass buffClass = isBuffClass(buf);
            if (buffClass == eBuffClass_Buff)
            {
                m_sortedBuffs.push_back(buf);
            }
            else if (buffClass == eBuffClass_DeBuff && debuffCount < debuffs.size())
            {
                debuffs[debuffCount++] = buf;
            }
        }

        // Legacy BuffSort called push_front for buffs and push_back for debuffs while
        // walking the ascending std::map, placing buffs in descending order then debuffs ascending.
        std::reverse(m_sortedBuffs.begin(), m_sortedBuffs.end());
        m_sortedBuffs.insert(m_sortedBuffs.end(), debuffs.begin(), debuffs.begin() + debuffCount);
    }

    std::vector<eBuffState> m_sortedBuffs;
    const void*             m_cachedHero    = nullptr;
    std::uint64_t           m_cachedVersion = 0;
    bool                    m_valid         = false;
};

class BuffTooltipCache
{
public:
    static constexpr int         MaxLines     = 30;
    static constexpr std::size_t MaxLineChars = 100;

    struct Line
    {
        wchar_t text[MaxLineChars] = {};
        int     color              = 0;
        int     bold               = 0;
    };

    // Rebuilds cached tooltip lines only when (buffType, remainingSeconds, locale) changes.
    // Returns true if rebuilt, false on a steady-state hit.
    template <typename PopulateFn>
    bool Ensure(eBuffState buffType, std::int64_t remainingSeconds, const char* locale, PopulateFn&& populate)
    {
        if (m_valid && m_buffType == buffType && m_remainingSeconds == remainingSeconds && m_locale == locale)
        {
            return false;
        }

        m_lineCount = 0;
        populate(*this);
        m_buffType         = buffType;
        m_remainingSeconds = remainingSeconds;
        m_locale           = locale;
        m_valid            = true;
        return true;
    }

    void AppendLine(const wchar_t* text, int color, int bold) noexcept
    {
        if (m_lineCount >= MaxLines)
        {
            return;
        }
        Line& slot = m_lines[m_lineCount];
        std::wmemset(slot.text, L'\0', MaxLineChars);
        if (text != nullptr)
        {
            std::wcsncpy(slot.text, text, MaxLineChars - 1);
            slot.text[MaxLineChars - 1] = L'\0';
        }
        slot.color = color;
        slot.bold  = bold;
        ++m_lineCount;
    }

    void Invalidate() noexcept
    {
        m_valid            = false;
        m_buffType         = eBuffNone;
        m_remainingSeconds = -1;
        m_locale           = nullptr;
        m_lineCount        = 0;
    }

    bool                               IsValid() const noexcept { return m_valid; }
    int                                LineCount() const noexcept { return m_lineCount; }
    const std::array<Line, MaxLines>&  Lines() const noexcept { return m_lines; }

private:
    bool                         m_valid            = false;
    eBuffState                   m_buffType         = eBuffNone;
    std::int64_t                 m_remainingSeconds = -1;
    const char*                  m_locale           = nullptr;
    int                          m_lineCount        = 0;
    std::array<Line, MaxLines>   m_lines{};
};
}  // namespace UI::HUD
