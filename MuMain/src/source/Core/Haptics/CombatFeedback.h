#pragma once

#include "Core/Haptics/CombatScore.h"

namespace Core::Haptics::Combat
{
struct HitCue
{
    bool attributed = false; // also true for an intentionally coalesced/ambiguous hit
    ControllerPhrase phrase{};
};

// Stateful correlation for the legacy result packet, which includes the
// victim but neither the attacker nor the skill. Source-bearing cast/pet
// receipts can select a score without this inference.
class Feedback
{
public:
    void Reset() { *this = Feedback{}; }
    void SetActor(int id, unsigned cls)
    {
        if (m_actor != id || m_class != cls)
        {
            Reset();
            m_actor = id;
            m_class = cls;
        }
    }

    void RequestBasic(int target, AttackStyle style, std::uint64_t now)
    {
        if (target >= 0 && target != m_actor && style != AttackStyle::Unidentified)
            Push(0, target, style, false, now);
    }

    void RequestSkill(unsigned id, int target, bool area, std::uint64_t now)
    {
        if (const auto* entry = FindSkill(id); entry && HasPersonalDamage(GestureFor(*entry)))
        {
            if (target == m_actor)
                target = -1;
            if (target >= 0 || area)
                Push(id, target, AttackStyle::Unidentified, area, now);
        }
    }

    ControllerPhrase ConfirmedCast(unsigned id, int target, std::uint64_t now, bool accepted = true)
    {
        const auto* score = FindSkill(id);
        if (!score)
            return {};

        // The standard server serializes Force Wave as Force, for the same
        // explicit target. Never reverse that translation on a remote cast.
        if (id == 60 && target >= 0)
        {
            Intent* force = nullptr;
            for (auto& hint : m_intents)
                if (Recent(hint, now) && hint.target == target && (hint.skill == 60 || hint.skill == 66 || hint.skill == 509) &&
                    (!force || hint.serial > force->serial))
                    force = &hint;
            if (force)
                id = force->skill;
            score = FindSkill(id);
        }

        const auto g = GestureFor(*score);
        if (score->base == 40)
            m_novaActive = false;
        if (!accepted)
            return SkillPhrase(m_class, id, Phase::Denied);
        if (DuplicateCast(score->base, now))
            return {};

        if (g == Gesture::Charge)
        {
            m_novaActive = true;
            m_novaAt = now;
            m_novaStep = 0;
            m_novaSkill = id;
        }

        if (HasPersonalDamage(g))
        {
            Intent* matching = nullptr;
            for (auto& hint : m_intents)
            {
                if (!Recent(hint, now) || !hint.skill || (hint.target >= 0 && target >= 0 && hint.target != target))
                    continue;
                const auto* request = FindSkill(hint.skill);
                if (request && request->base == score->base && (!matching || hint.serial > matching->serial))
                    matching = &hint;
            }
            if (!matching)
                matching = &Push(id, target, AttackStyle::Unidentified, g == Gesture::Area || g == Gesture::Streak, now);
            else if (target >= 0 && matching->target < 0)
                matching->target = target;
            else if (target >= 0 && matching->target == target)
                matching->time = now; // a confirmed projectile/streak can land after the request window

            // Damage often arrives BEFORE the animation (targeted and area
            // server handlers). One full phrase, not two for the same action.
            if (matching->played)
                return {};
            matching->played = true;
        }
        return SkillPhrase(m_class, id, Phase::Cast);
    }

    HitCue ConfirmedDamage(int target, bool damage, unsigned grade, bool streak, std::uint64_t now,
                           bool finalStreak = false)
    {
        Intent* basic = nullptr;
        Intent* ability = nullptr;
        bool ambiguous = false;
        bool ownArea = false;
        bool alreadyResolved = false;
        bool recentPet = false;
        for (auto& hint : m_intents)
        {
            if (!Recent(hint, now))
                continue;
            ownArea |= hint.area && !hint.resultClosed;
            if (hint.target != target)
                continue;
            if (hint.style == AttackStyle::RavenSingle || hint.style == AttackStyle::RavenArea)
            {
                recentPet = true;
                continue;
            }
            if (!hint.skill)
            {
                if (!hint.played && (!basic || hint.serial < basic->serial))
                    basic = &hint;
                continue;
            }
            const auto* sk = FindSkill(hint.skill);
            if (streak && sk && GestureFor(*sk) != Gesture::Streak)
                continue;
            if (hint.resultClosed)
            {
                alreadyResolved = true;
                continue;
            }
            if (ability && ability->skill != hint.skill)
                ambiguous = true;
            if (!ability || hint.serial > ability->serial)
                ability = &hint;
        }
        // With simultaneous contenders the packet cannot identify who hit
        // or which spell proc occurred. The explicit cast remains audible.
        if (ambiguous || recentPet || (basic && (ability || ownArea)))
            return {true, {}};
        if (streak && !ability)
            return {ownArea || alreadyResolved, {}}; // a continuation is never a basic swing
        if (ability)
        {
            const auto* skill = FindSkill(ability->skill);
            // Exact direct hits have one result; the explicit RF final flag
            // retires a streak. Keep old context just for cast dedupe, not
            // as a contestant for the next different move on the same target.
            if (finalStreak || (!streak && !ability->area && skill && GestureFor(*skill) == Gesture::Damage))
                ability->resultClosed = true;
            if (ability->played || !damage)
                return {true, {}};
            ability->played = true;
            return {true, SkillPhrase(m_class, ability->skill, Phase::Contact, grade)};
        }
        if (basic)
        {
            basic->played = true;
            // Consume exactly one FIFO basic intent per personal damage ack.
            return {true, AttackPhrase(m_class, basic->style, damage ? Phase::Contact : Phase::Miss, grade)};
        }
        return {ownArea || alreadyResolved, {}};
    }

    ControllerPhrase PetAttack(int target, bool area, std::uint64_t now)
    {
        const auto style = area ? AttackStyle::RavenArea : AttackStyle::RavenSingle;
        // Record all explicitly attributed targets even when one parent
        // range beat absorbs the follow-up SingleTarget animation packets.
        if (target >= 0)
            Push(0, target, style, false, now);
        if (m_petAttacked && now >= m_petAt && now - m_petAt < 245)
            return {};
        m_petAttacked = true;
        m_petAt = now;
        return AttackPhrase(m_class, style, Phase::Cast);
    }

    ControllerPhrase NovaStage(unsigned id, unsigned step, std::uint64_t now)
    {
        if ((id != 58 && id != 40) || !m_novaActive || now < m_novaAt || now - m_novaAt > 6700 ||
            step <= m_novaStep || step > 12)
            return {};
        m_novaStep = step;
        if (step != 1 && step != 5 && step != 9)
            return {};
        return SkillPhrase(m_class, m_novaSkill, Phase::ChargeStep, (step - 1) / 4);
    }

    void EndNova() { m_novaActive = false; }
    void RequestTeleport(unsigned x, unsigned y, int map, std::uint64_t now)
    {
        m_teleport = {true, x, y, map, now};
    }

    ControllerPhrase OwnTeleport(unsigned x, unsigned y, int map, std::uint64_t now)
    {
        if (!m_teleport.active)
            return {};
        const auto t = m_teleport;
        m_teleport.active = false;
        if (x != t.x || y != t.y || t.map != map || now < t.time || now - t.time > 1000)
            return {};
        return SkillPhrase(m_class, 6, Phase::Cast);
    }

private:
    struct Intent
    {
        unsigned skill = 0;
        int target = -1;
        AttackStyle style = AttackStyle::Unidentified;
        bool area = false;
        bool played = false;
        bool resultClosed = false;
        std::uint64_t time = 0, serial = 0;
    };
    struct Stamp { unsigned skill = 0; std::uint64_t time = 0; };

    static bool Recent(const Intent& i, std::uint64_t now)
    {
        if (!i.serial || now < i.time)
        {
            return false;
        }
        unsigned window = 0;
        if (i.skill)
        {
            window = i.area ? 430 : 640;
        }
        else
        {
            window = IsProjectile(i.style) ? 550 : 390;
        }
        return now - i.time <= window;
    }

    Intent& Push(unsigned skill, int target, AttackStyle style, bool area, std::uint64_t now)
    {
        auto& next = m_intents[m_cursor];
        m_cursor = (m_cursor + 1) % m_intents.size();
        next = {skill, target, style, area, false, false, now, ++m_serial};
        return next;
    }

    bool DuplicateCast(unsigned canonical, std::uint64_t now)
    {
        for (const auto& tag : m_casts)
            if (tag.skill == canonical && now >= tag.time && now - tag.time < 230)
                return true;
        m_casts[m_castCursor] = {canonical, now};
        m_castCursor = (m_castCursor + 1) % m_casts.size();
        return false;
    }

    struct Teleport { bool active = false; unsigned x = 0, y = 0; int map = -1; std::uint64_t time = 0; };

    int m_actor = -1;
    unsigned m_class = CLASS_UNDEFINED;
    std::array<Intent, 16> m_intents{};
    std::array<Stamp, 12> m_casts{};
    std::size_t m_cursor = 0, m_castCursor = 0;
    std::uint64_t m_serial = 0, m_petAt = 0, m_novaAt = 0;
    bool m_petAttacked = false, m_novaActive = false;
    unsigned m_novaSkill = 58, m_novaStep = 0;
    Teleport m_teleport;
};

// The game client pumps sends, packets and SDL changes on the game thread.
// Tests instantiate a private Feedback instead of using this gameplay state.
inline Feedback& LocalFeedback()
{
    static Feedback state;
    return state;
}
}
