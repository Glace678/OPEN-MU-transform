#pragma once

#include <array>
#include <cstdint>
#include <initializer_list>
#include <iterator>

#include "Core/Enums/GlobalEnums_5.h"
#include "Core/Enums/GlobalEnums_6.h"
#include "Core/Haptics/Haptics.h"

namespace Core::Haptics::Combat
{
enum class Gesture : std::uint8_t { Damage, Area, Streak, Support, Control, Summon, Movement, Charge };
enum class Phase : std::uint8_t { Cast, Contact, Miss, ChargeStep, Denied };
enum class AttackStyle : std::uint8_t
{
    Unidentified,
#define MU_ATTACK_CUE(name, ...) name,
#include "Core/Haptics/CombatAttackScore.inc"
#undef MU_ATTACK_CUE
    Count
};

struct Beat
{
    int low = 0, high = 0, on = 0, rest = 0;
};
struct Phrase
{
    std::array<Beat, 3> beats{};
    std::uint8_t count = 0;
};
// Accept an aggregate list of Beat values without a template argument per beat.
constexpr Phrase MakePhraseFrom(std::initializer_list<Beat> beats)
{
    Phrase result;
    for (const auto& beat : beats)
        result.beats[result.count++] = beat;
    return result;
}

struct SkillDescription
{
    std::uint16_t id;
    std::uint32_t classMask; // client roster bit; not a permission or an override of server data
    Gesture gesture;
    std::uint16_t base;
    std::uint8_t grade;
    Phrase phrase;
};
inline constexpr SkillDescription Skills[] = {
#define MU_COMBAT_SKILL(id, name, classes, gesture, ...) {id, classes, Gesture::gesture, id, 0, MakePhraseFrom({__VA_ARGS__})},
#define MU_COMBAT_ALIAS(id, name, classes, parent, grade) {id, classes, Gesture::Damage, parent, grade, {}},
#include "Core/Haptics/CombatSkillScore.inc"
#undef MU_COMBAT_SKILL
#undef MU_COMBAT_ALIAS
};

inline constexpr std::array<Phrase, static_cast<unsigned>(AttackStyle::Count)> Attacks = {{
    {}, // no local animation evidence; do not guess a weapon
#define MU_ATTACK_CUE(name, ...) MakePhraseFrom({__VA_ARGS__}),
#include "Core/Haptics/CombatAttackScore.inc"
#undef MU_ATTACK_CUE
}};

struct Tone { int low, high, time, rest, edge; };
inline constexpr Tone ClassTones[] = {
    { 79, 118,   0,  3,  6}, // Wizard: clean/bright spell front
    {116,  87,   4,  0, -3}, // Knight: steel and mass
    { 76, 125,  -2,  2,  3}, // Elf: adroit draw and thin ringing accent
    {106, 108,   1, -3,  2}, // Magic Gladiator: balanced blade and sorcery
    {113,  92,   5,  6, -5}, // Dark Lord: deliberate and weighty
    { 94, 111,   2,  7, -4}, // Summoner: delayed, lighter haunting echo
    {117,  96,  -1, -7,  1}, // Rage Fighter: percussive and tight
    { 82, 122,   1,  4,  7}, // Soul Master
    {120,  92,   3,  2, -1}, // Blade Knight
    { 80, 127,  -1,  3,  5}, // Muse Elf
    { 99, 115,   3,  9, -3}, // Bloody Summoner
    { 86, 128,   2,  7,  9}, // Grand Master
    {125,  96,   5,  4,  1}, // Blade Master
    { 84, 132,   0,  5,  7}, // High Elf
    {112, 114,   3, -2,  4}, // Duel Master
    {119,  98,   7,  8, -3}, // Lord Emperor
    {103, 121,   4, 11,  0}, // Dimension Master
    {125, 102,   1, -6,  3}, // Fist Master (client CLASS_TEMPLENIGHT)
};
static_assert(std::size(ClassTones) == CLASS_END + 1, "A new playable class needs its own controller tone");

constexpr Tone CharacterTone(unsigned cls)
{
    return cls < std::size(ClassTones) ? ClassTones[cls] : Tone{100, 100, 0, 0, 0};
}

constexpr std::size_t FindSkillIndex(unsigned id)
{
    std::size_t a = 0, b = std::size(Skills);
    while (a < b)
    {
        const auto m = a + (b - a) / 2;
        if (Skills[m].id < id)
            a = m + 1;
        else
            b = m;
    }
    return a < std::size(Skills) && Skills[a].id == id ? a : std::size(Skills);
}

constexpr const SkillDescription* FindSkill(unsigned id)
{
    const auto index = FindSkillIndex(id);
    return index < std::size(Skills) ? &Skills[index] : nullptr;
}

constexpr Gesture GestureFor(const SkillDescription& skill) { return FindSkill(skill.base)->gesture; }
constexpr bool HasPersonalDamage(Gesture g) { return g == Gesture::Damage || g == Gesture::Area || g == Gesture::Streak; }

constexpr int Limit(int n, int low, int high)
{
    if (n < low)
    {
        return low;
    }
    if (n > high)
    {
        return high;
    }
    return n;
}

constexpr AttackStyle StyleFromAnimation(int animation, bool dualWield, bool staff)
{
    switch (animation)
    {
        case PLAYER_ATTACK_FIST: return AttackStyle::Unarmed;
        case PLAYER_ATTACK_SWORD_RIGHT1:
        case PLAYER_ATTACK_SWORD_RIGHT2:
            if (staff)
            {
                return AttackStyle::Staff;
            }
            if (dualWield)
            {
                return AttackStyle::DualRight;
            }
            return AttackStyle::SwordRight;
        case PLAYER_ATTACK_SWORD_LEFT1:
        case PLAYER_ATTACK_SWORD_LEFT2: return dualWield ? AttackStyle::DualLeft : AttackStyle::SwordLeft;
        case PLAYER_ATTACK_TWO_HAND_SWORD1:
        case PLAYER_ATTACK_TWO_HAND_SWORD2:
        case PLAYER_ATTACK_TWO_HAND_SWORD3: return AttackStyle::Greatsword;
        case PLAYER_ATTACK_TWO_HAND_SWORD_TWO: return AttackStyle::Runeblade;
        case PLAYER_SKILL_WEAPON1:
        case PLAYER_SKILL_WEAPON2: return AttackStyle::Staff;
        case PLAYER_ATTACK_SPEAR1: return AttackStyle::Spear;
        case PLAYER_ATTACK_SCYTHE1:
        case PLAYER_ATTACK_SCYTHE2:
        case PLAYER_ATTACK_SCYTHE3: return AttackStyle::Scythe;
        case PLAYER_ATTACK_BOW: return AttackStyle::Bow;
        case PLAYER_ATTACK_CROSSBOW: return AttackStyle::Crossbow;
        case PLAYER_ATTACK_FLY_BOW: return AttackStyle::WingBow;
        case PLAYER_ATTACK_FLY_CROSSBOW: return AttackStyle::WingCrossbow;
        case PLAYER_ATTACK_RIDE_SWORD: return AttackStyle::MountedBlade;
        case PLAYER_ATTACK_RIDE_TWO_HAND_SWORD: return AttackStyle::MountedGreatsword;
        case PLAYER_ATTACK_RIDE_SPEAR: return AttackStyle::MountedSpear;
        case PLAYER_ATTACK_RIDE_SCYTHE: return AttackStyle::MountedScythe;
        case PLAYER_ATTACK_RIDE_BOW: return AttackStyle::MountedBow;
        case PLAYER_ATTACK_RIDE_CROSSBOW: return AttackStyle::MountedCrossbow;
        case PLAYER_ATTACK_RIDE_HORSE_SWORD: return AttackStyle::DarkHorse;
        case PLAYER_FENRIR_ATTACK: return AttackStyle::FenrirClaw;
        case PLAYER_FENRIR_ATTACK_ONE_SWORD: return AttackStyle::FenrirBlade;
        case PLAYER_FENRIR_ATTACK_TWO_SWORD: return AttackStyle::FenrirDual;
        case PLAYER_FENRIR_ATTACK_SPEAR: return AttackStyle::FenrirSpear;
        case PLAYER_FENRIR_ATTACK_BOW: return AttackStyle::FenrirBow;
        case PLAYER_FENRIR_ATTACK_CROSSBOW: return AttackStyle::FenrirCrossbow;
        case PLAYER_FENRIR_ATTACK_DARKLORD_SWORD: return AttackStyle::FenrirLord;
        case PLAYER_RAGE_UNI_ATTACK: return AttackStyle::MountedFist;
        case PLAYER_RAGE_UNI_ATTACK_ONE_RIGHT:
        case PLAYER_RAGE_FENRIR_ATTACK_RIGHT: return AttackStyle::MountedGauntlet;
        default: return AttackStyle::Unidentified;
    }
}

constexpr bool IsProjectile(AttackStyle style)
{
    return style == AttackStyle::Bow || style == AttackStyle::Crossbow || style == AttackStyle::WingBow ||
           style == AttackStyle::WingCrossbow || style == AttackStyle::MountedBow || style == AttackStyle::MountedCrossbow ||
           style == AttackStyle::FenrirBow || style == AttackStyle::FenrirCrossbow;
}

constexpr std::uint32_t Key(unsigned cls, unsigned ability, Phase phase, bool basic)
{
    // Never overlap the default event-key range. Include raw ID so two mastery
    // abilities are never silently coupled. Name space is static/bounded.
    return (basic ? 0x20000000u : 0x10000000u) | ((cls & 0xffu) << 20) |
           ((ability & 0xffffu) << 4) | static_cast<unsigned>(phase);
}

namespace detail
{
constexpr int ContactPriority(unsigned resultGrade)
{
    switch (resultGrade)
    {
        case 2:
            return 72;
        case 1:
            return 68;
        default:
            return 55;
    }
}

constexpr int BaseAccent(Phase phase, Gesture gesture, unsigned resultGrade)
{
    if (phase == Phase::Contact)
    {
        return 100 + 12 * static_cast<int>(resultGrade);
    }
    if (phase == Phase::Cast && HasPersonalDamage(gesture))
    {
        return 75;
    }
    if (phase == Phase::Denied)
    {
        return 55;
    }
    if (phase == Phase::ChargeStep)
    {
        return 45;
    }
    return 100;
}
}

constexpr ControllerPhrase Compose(unsigned cls, Phrase motif, unsigned grade, Phase phase, Gesture gesture,
                                   std::uint32_t key, unsigned resultGrade)
{
    ControllerPhrase group;
    group.key = key;
    const auto tone = CharacterTone(cls);
    switch (phase)
    {
        case Phase::Cast:       group.priority = 51; group.repeatMs = 235; break;
        case Phase::Contact:
            group.priority = detail::ContactPriority(resultGrade);
            group.repeatMs = resultGrade ? 285 : 165;
            break;
        case Phase::Miss:       group.priority = 35; group.repeatMs = 370; break;
        case Phase::ChargeStep: group.priority = 47; group.repeatMs = 270; break;
        case Phase::Denied:     group.priority = 56; group.repeatMs = 350; break;
    }
    if (phase == Phase::Cast && gesture == Gesture::Charge)
        group.repeatMs = 320;
    if (phase == Phase::Cast && gesture == Gesture::Streak)
        group.repeatMs = 350;
    if (phase == Phase::Miss || phase == Phase::Denied || phase == Phase::ChargeStep)
        motif.count = 1;
    group.count = motif.count;
    // Give one strong stroke a secondary actuator floor rather than raising
    // the whole phrase. A pad driven mainly by one motor can recover the cue;
    // weaker tails/rests still carry the class and skill rhythm on dual pads.
    unsigned anchor = 0;
    for (unsigned i = 1; i < motif.count; ++i)
    {
        const auto weight = [](const Beat& beat) {
            return (beat.low > beat.high ? beat.low : beat.high) * (beat.on + 42);
        };
        if (weight(motif.beats[i]) > weight(motif.beats[anchor]))
            anchor = i;
    }
    for (unsigned i = 0; i < motif.count; ++i)
    {
        const auto beat = motif.beats[i];
        int accent = detail::BaseAccent(phase, gesture, resultGrade);
        accent += static_cast<int>(grade) * 4;
        // Class colour is different on the first attack than on its echoes.
        int low  = (beat.low  * tone.low  * accent + 5000) / 10000 + (i ? -tone.edge : tone.edge);
        int high = (beat.high * tone.high * accent + 5000) / 10000 + (i ? tone.edge : -tone.edge);
        int on = beat.on + tone.time + 2 * static_cast<int>(grade);
        int rest = i ? Limit(beat.rest + tone.rest + static_cast<int>(grade), 16, 86) : 0;
        if (phase == Phase::Miss)
        {
            low = 0;
            high = Limit(8 + beat.high / 5, 8, 19);
            on = 20;
        }
        if (phase == Phase::Denied)
        {
            low = Limit(17 + beat.low / 3 - tone.edge / 2, 15, 36);
            high = 2;
            on = 37;
        }
        if (phase == Phase::ChargeStep)
        {
            on = 27;
            high += 3 * static_cast<int>(resultGrade);
        }
        if (i == anchor && (phase == Phase::Cast || phase == Phase::Contact))
        {
            group.motorAnchor = static_cast<std::uint8_t>(i);
            const int main = low > high ? low : high;
            const int lowFloor = Limit(16 + main / 4, 19, 32);
            const int highFloor = Limit(12 + main / 4, 16, 25);
            low = low < lowFloor ? lowFloor : low;
            high = high < highFloor ? highFloor : high;
            if (on < 39)
                on += 9; // leave short motions short; avoid a forceful longer boom
        }
        group.pulses[i] = {Limit(low, 0, 86) / 100.0f, Limit(high, 0, 77) / 100.0f,
                           static_cast<std::uint32_t>(Limit(on, 18, 120)), static_cast<std::uint32_t>(rest)};
    }
    return group;
}

constexpr ControllerPhrase AttackPhrase(unsigned cls, AttackStyle style, Phase phase, unsigned resultGrade = 0)
{
    const auto i = static_cast<unsigned>(style);
    if (i == 0 || i >= Attacks.size())
        return {};
    return Compose(cls, Attacks[i], 0, phase, Gesture::Damage, Key(cls, i, phase, true), resultGrade);
}

constexpr ControllerPhrase SkillPhrase(unsigned cls, unsigned id, Phase phase, unsigned resultGrade = 0)
{
    const auto* skill = FindSkill(id);
    if (!skill)
        return {};
    const auto* root = FindSkill(skill->base);
    return Compose(cls, root->phrase, skill->grade, phase, root->gesture, Key(cls, id, phase, false), resultGrade);
}

constexpr bool CompleteSkillScore()
{
    for (std::size_t i = 0; i < std::size(Skills); ++i)
    {
        const auto& row = Skills[i];
        if ((i && Skills[i - 1].id >= row.id) || row.classMask == 0)
            return false;
        const auto root = FindSkillIndex(row.base);
        if (root == std::size(Skills) || Skills[root].base != Skills[root].id || !Skills[root].phrase.count)
            return false;
    }
    return true;
}
static_assert(CompleteSkillScore(), "Every supported active skill ID must resolve to an authored phrase");
}
