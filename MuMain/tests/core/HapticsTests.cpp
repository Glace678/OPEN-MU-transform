#include <doctest.h>
#include "Network/Server/ServerResultHapticPolicy.h"
#include "Network/Server/CombatHapticPolicy.h"
#include "Network/Server/GameplayCueTypes.h"

#include <cmath>
#include <limits>

#include "Core/Haptics/Haptics.h"
#include "Core/Haptics/CombatFeedback.h"
#include <set>
#include <tuple>

#include <vector>

using namespace Core::Haptics;

namespace
{
struct RumbleCall
{
    std::uint16_t low;
    std::uint16_t high;
    std::uint32_t durationMs;
};

class FakeHapticOutput final : public IHapticOutput
{
public:
    bool SupportsRumble() const override { return supported; }
    void Play(std::uint16_t low, std::uint16_t high, std::uint32_t durationMs) override
    {
        calls.push_back({low, high, durationMs});
    }
    void Stop() override { ++stopCount; }

    bool                    supported = true;
    std::vector<RumbleCall> calls;
    int                     stopCount = 0;
};
}

TEST_CASE("Legacy handset: Purchase haptic uses two server-result pulses and the specified gap")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);
    REQUIRE(scheduler.Publish(HapticEvent::PurchaseSucceeded, 100.0));
    REQUIRE(output.calls.size() == 1);
    CHECK(output.calls[0].durationMs == 55);
    CHECK(output.calls[0].low == doctest::Approx(0.25 * 0.70 * 65535).epsilon(0.001));
    CHECK(output.calls[0].high == doctest::Approx(0.45 * 0.70 * 65535).epsilon(0.001));

    scheduler.Update(155.0);
    CHECK(output.stopCount == 1);
    scheduler.Update(209.0);
    CHECK(output.calls.size() == 1);
    scheduler.Update(210.0);
    REQUIRE(output.calls.size() == 2);
    CHECK(output.calls[1].durationMs == 45);
}

TEST_CASE("Concurrent pulses mix by the stronger value on each motor")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);
    REQUIRE(scheduler.Publish(HapticEvent::CriticalHit, 0.0));
    REQUIRE(scheduler.Publish(HapticEvent::Confirmed, 0.0));
    // The weaker UI pulse does not restart or shorten the critical-hit pulse.
    REQUIRE(output.calls.size() == 1);
    CHECK(output.calls.back().low == doctest::Approx(0.55 * 0.70 * 65535).epsilon(0.001));
    CHECK(output.calls.back().high == doctest::Approx(0.68 * 0.70 * 65535).epsilon(0.001));
}

TEST_CASE("High frequency events are rate limited and stop clears the queue")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);
    CHECK(scheduler.Publish(HapticEvent::FocusMoved, 100.0));
    CHECK_FALSE(scheduler.Publish(HapticEvent::FocusMoved, 150.0));
    CHECK(scheduler.Publish(HapticEvent::FocusMoved, 170.0));

    scheduler.Stop();
    CHECK(output.stopCount >= 1);
    const auto callCount = output.calls.size();
    scheduler.Update(1000.0);
    CHECK(output.calls.size() == callCount);
}

TEST_CASE("Repeated equal-strength hits extend the hardware rumble deadline")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);

    REQUIRE(scheduler.Publish(HapticEvent::NormalHit, 0.0));
    REQUIRE(output.calls.size() == 1);
    CHECK(output.calls.back().durationMs == 45);

    REQUIRE(scheduler.Publish(HapticEvent::NormalHit, 40.0));
    REQUIRE(output.calls.size() == 2);
    CHECK(output.calls.back().durationMs == 45);
}

TEST_CASE("UI test feedback cannot override a higher-priority combat event")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);

    REQUIRE(scheduler.Publish(HapticEvent::Injured, 0.0));
    REQUIRE(scheduler.Publish(HapticEvent::LongTest, 0.0));
    REQUIRE(output.calls.size() == 1);
    CHECK(output.calls.back().low == doctest::Approx(0.65 * 0.70 * 65535).epsilon(0.001));
    CHECK(output.calls.back().high == doctest::Approx(0.25 * 0.70 * 65535).epsilon(0.001));
}

TEST_CASE("Disabling a category immediately clears active feedback")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);
    REQUIRE(scheduler.Publish(HapticEvent::NormalHit, 0.0));

    auto settings          = scheduler.GetSettings();
    settings.combatEnabled = false;
    scheduler.SetSettings(settings);
    CHECK(output.stopCount >= 1);

    const auto callCount = output.calls.size();
    scheduler.Update(10.0);
    CHECK(output.calls.size() == callCount);
}

TEST_CASE("Long test pulse is bounded to 500 milliseconds")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);
    REQUIRE(scheduler.Publish(HapticEvent::LongTest, 0.0));
    REQUIRE(output.calls.size() == 1);
    CHECK(output.calls.front().durationMs == 500);
}

TEST_CASE("Server response haptics preserve protocol-specific result codes")
{
    using Network::Server::HapticForResult;
    using Network::Server::ResultOperation;
    CHECK(HapticForResult(ResultOperation::JoinServer, 1) == HapticEvent::Confirmed);
    CHECK(HapticForResult(ResultOperation::JoinServer, 0) == HapticEvent::OperationFailed);
    CHECK(HapticForResult(ResultOperation::CreateCharacter, 1) == HapticEvent::Confirmed);
    CHECK(HapticForResult(ResultOperation::CreateCharacter, 2) == HapticEvent::OperationFailed);
    CHECK(HapticForResult(ResultOperation::DeleteCharacter, 1) == HapticEvent::Confirmed);
    CHECK(HapticForResult(ResultOperation::DeleteCharacter, 3) == HapticEvent::OperationFailed);
    CHECK(HapticForResult(ResultOperation::Party, 5) == HapticEvent::Confirmed);
    CHECK(HapticForResult(ResultOperation::Party, 0) == HapticEvent::OperationFailed);
    CHECK(HapticForResult(ResultOperation::GuildJoin, 1) == HapticEvent::Confirmed);
    CHECK(HapticForResult(ResultOperation::GuildJoin, 0xA1) == HapticEvent::OperationFailed);
    for (int code : {1, 4, 5})
        CHECK(HapticForResult(ResultOperation::GuildLeave, code) == HapticEvent::Confirmed);
    CHECK(HapticForResult(ResultOperation::GuildLeave, 2) == HapticEvent::OperationFailed);
    CHECK(HapticForResult(ResultOperation::GuildCreate, 1) == HapticEvent::Confirmed);
    CHECK(HapticForResult(ResultOperation::GuildCreate, 6) == HapticEvent::OperationFailed);
    CHECK(HapticForResult(ResultOperation::LegacyQuest, 0) == HapticEvent::Confirmed);
    CHECK(HapticForResult(ResultOperation::LegacyQuest, 1) == HapticEvent::OperationFailed);
    CHECK(HapticForResult(ResultOperation::QuestComplete, 1) == HapticEvent::QuestCompleted);
    CHECK(HapticForResult(ResultOperation::QuestComplete, 2) == HapticEvent::OperationFailed);
    CHECK(HapticForResult(ResultOperation::QuestComplete, 3) == HapticEvent::OperationFailed);
}

TEST_CASE("Input acknowledgement does not replace combat or transaction feedback")
{
    CHECK(HapticScheduler::PatternFor(HapticEvent::InputAcknowledged).priority <
          HapticScheduler::PatternFor(HapticEvent::NormalHit).priority);
    CHECK(HapticScheduler::PatternFor(HapticEvent::InputAcknowledged).priority <
          HapticScheduler::PatternFor(HapticEvent::PurchaseSucceeded).priority);
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);
    CHECK(scheduler.Publish(HapticEvent::InputAcknowledged, 0.0));
    CHECK_FALSE(scheduler.Publish(HapticEvent::InputAcknowledged, 1.0));
    CHECK(scheduler.Publish(HapticEvent::InputAcknowledged, 40.0));
}

TEST_CASE("Test pulses bypass category switches but respect the master switch")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);
    HapticSettings   settings;
    settings.uiEnabled = false;
    scheduler.SetSettings(settings);

    CHECK_FALSE(scheduler.Publish(HapticEvent::Confirmed, 0.0));
    CHECK(scheduler.Publish(HapticEvent::ShortTest, 0.0));

    settings.enabled = false;
    scheduler.SetSettings(settings);
    CHECK_FALSE(scheduler.Publish(HapticEvent::LongTest, 100.0));
}

TEST_CASE("Every gamepad score reproduces its amplitudes, onsets and rests on a fake output")
{
    for (int i = 0; i < static_cast<int>(HapticEvent::Count); ++i)
    {
        auto event = static_cast<HapticEvent>(i);
        CAPTURE(i);
        const auto& phrase = HapticScheduler::PatternFor(event);
        REQUIRE_FALSE(phrase.pulses.empty());
        CHECK(phrase.repeatMs > 0);
        FakeHapticOutput out;
        HapticScheduler scheduler(out);
        double time = 100;
        REQUIRE(scheduler.Publish(event, time));
        if (event == HapticEvent::Confirmed || event == HapticEvent::InputAcknowledged || event == HapticEvent::LevelUp)
        {
            CHECK(out.calls.empty());
            time += 22;
        }
        const double onset = time;
        std::size_t call = 0;
        for (const auto& beat : phrase.pulses)
        {
            if (call != 0)
            {
                REQUIRE(beat.delayBeforeMs >= 30);
                scheduler.Update(time);
                const auto before = out.calls.size();
                scheduler.Update(time + beat.delayBeforeMs - 1);
                CHECK(out.calls.size() == before);
            }
            time += beat.delayBeforeMs;
            scheduler.Update(time);
            REQUIRE(out.calls.size() == call + 1);
            CHECK(out.calls[call].durationMs == beat.durationMs);
            CHECK(beat.durationMs > 0);
            CHECK(beat.durationMs <= 200);
            CHECK(beat.lowFrequency >= 0);
            CHECK(beat.lowFrequency <= .75f);
            CHECK(beat.highFrequency >= 0);
            CHECK(beat.highFrequency <= .75f);
            CHECK(out.calls[call].low == static_cast<unsigned>(std::lround(beat.lowFrequency * .70f * 65535)));
            CHECK(out.calls[call].high == static_cast<unsigned>(std::lround(beat.highFrequency * .70f * 65535)));
            time += beat.durationMs;
            ++call;
        }
        CHECK(time - onset <= 500);
        CHECK(phrase.repeatMs >= time - onset);
        scheduler.Update(time);
        CHECK(out.stopCount >= 1);
    }
}

TEST_CASE("Boss signature is reserved for a credited local monster kill, not a bystander or PvP")
{
    using Network::Server::KillFeedback;
    CHECK_FALSE(KillFeedback(false, false, true, true));
    CHECK_FALSE(KillFeedback(false, true, false, true));
    CHECK(KillFeedback(true, false, false, false) == HapticEvent::Died);
    CHECK(KillFeedback(false, true, true, false) == HapticEvent::MonsterDefeated);
    CHECK(KillFeedback(false, true, true, true) == HapticEvent::BossDefeated);
    using Network::Server::HitFeedback;
    CHECK_FALSE(HitFeedback(false, false, true, 3, true));
    CHECK_FALSE(HitFeedback(false, true, true, 4, false));
    CHECK_FALSE(HitFeedback(false, true, true, 5, false));
    CHECK_FALSE(HitFeedback(true, false, false, 0, false));
    CHECK(HitFeedback(true, false, true, 3, false) == HapticEvent::Injured);
    CHECK(HitFeedback(false, true, false, 0, false) == HapticEvent::Miss);
    CHECK(HitFeedback(false, true, true, 0, false) == HapticEvent::NormalHit);
    CHECK(HitFeedback(false, true, true, 3, false) == HapticEvent::CriticalHit);
    for (auto kind : {1u, 2u})
        CHECK(HitFeedback(false, true, true, kind, false) == HapticEvent::HeavyHit);
    CHECK(HitFeedback(false, true, true, 0, true) == HapticEvent::HeavyHit);
}

TEST_CASE("Gaps belong to a phrase; death interrupts a boss and suppressed events never replay")
{
    FakeHapticOutput out;
    HapticScheduler s(out);
    REQUIRE(s.Publish(HapticEvent::BossDefeated, 0));
    s.Update(110);
    CHECK_FALSE(s.Publish(HapticEvent::NormalHit, 115));
    CHECK_FALSE(s.Publish(HapticEvent::ItemPickedUp, 130));
    CHECK_FALSE(s.Publish(HapticEvent::BossDefeated, 170));
    REQUIRE(s.Publish(HapticEvent::Died, 175));
    const auto calls = out.calls.size();
    s.Update(2000);
    CHECK(out.calls.size() == calls);
}

TEST_CASE("Crowded fights have a finite on-time and a landmark reserve")
{
    FakeHapticOutput out;
    HapticScheduler s(out);
    double chargedRegular = 0;
    for (int t = 0; t < 5000; t += 5)
    {
        s.Update(t);
        for (auto e : {HapticEvent::NormalHit, HapticEvent::SkillArea, HapticEvent::Injured, HapticEvent::FocusMoved})
            if (s.Publish(e, t))
            {
                if (e == HapticEvent::Injured)
                    chargedRegular += out.calls.back().durationMs;
                else
                    for (const auto& pulse : HapticScheduler::PatternFor(e).pulses)
                        chargedRegular += pulse.durationMs;
            }
    }
    CHECK(chargedRegular > 300);
    CHECK(chargedRegular <= 310 + 5000 * .19);
    REQUIRE(s.Publish(HapticEvent::BossDefeated, 5000));
}

TEST_CASE("No replay after a frame stall or focus stop; intensity and unsupported pads are respected")
{
    FakeHapticOutput out;
    HapticScheduler s(out);
    auto settings = s.GetSettings();
    settings.intensityPercent = 20;
    s.SetSettings(settings);
    REQUIRE(s.Publish(HapticEvent::PurchaseSucceeded, 0));
    CHECK(out.calls.back().high == static_cast<unsigned>(std::lround(.30f * .20f * 65535)));
    s.Update(95);
    REQUIRE(out.calls.size() == 2);
    CHECK(out.calls.back().durationMs == 19);
    s.Stop();
    s.Update(112);
    CHECK(out.calls.size() == 2);
    REQUIRE(s.Publish(HapticEvent::LevelUp, 500));
    s.Update(3000);
    CHECK(out.calls.size() == 2); // a stale deferred cue never fires on resume
    out.supported = false;
    CHECK_FALSE(s.Publish(HapticEvent::Died, 3200));
    out.supported = true;
    settings.combatEnabled = false;
    s.SetSettings(settings);
    CHECK_FALSE(s.Publish(HapticEvent::Died, 3250));
    settings.intensityPercent = 0;
    s.SetSettings(settings);
    CHECK_FALSE(s.Publish(HapticEvent::ShortTest, 3500));
    CHECK_FALSE(s.Publish(HapticEvent::Count, 3600));
    CHECK_FALSE(s.Publish(HapticEvent::Confirmed, std::numeric_limits<double>::quiet_NaN()));
}

TEST_CASE("Additional gamepad events do not give a touch-only phone new vibrations")
{
    FakeHapticOutput out;
    HapticScheduler phone(out, HapticSurface::Handset);
    for (auto e : {HapticEvent::BossDefeated, HapticEvent::SkillCast, HapticEvent::ItemConsumed, HapticEvent::LevelUp})
        CHECK_FALSE(phone.Publish(e, 0));
    REQUIRE(phone.Publish(HapticEvent::ItemEquipped, 0));
    CHECK(out.calls.back().durationMs == 40); // old handset item move
}

TEST_CASE("Production game classifications follow the local campaign, skill and failed consumption packets")
{
    using namespace Network::Server;
    for (const int boss : {MONSTER_BALROG, MONSTER_HYDRA, MONSTER_DARK_PHOENIX, MONSTER_ILLUSION_OF_KUNDUN_7,
                           MONSTER_DARK_ELF_TRAINEE_SOLDIER, MONSTER_SELUPAN, MONSTER_EROHIM, MONSTER_HELL_MAINE,
                           MONSTER_BALGASS, MONSTER_NIGHTMARE, MONSTER_MEDUSA})
        CHECK(IsBossCueMonster(boss));
    CHECK_FALSE(IsBossCueMonster(MONSTER_BUDGE_DRAGON)); // ordinary monster, not a generic boss model
    CHECK_FALSE(IsBossCueMonster(MONSTER_UNDEFINED));
    CHECK(TargetedCastCue(AT_SKILL_COMBO) == HapticEvent::SkillCombo);
    CHECK(TargetedCastCue(AT_SKILL_HEALING) == HapticEvent::SkillSupport);
    CHECK(TargetedCastCue(AT_SKILL_SOUL_BARRIER_PROFICIENCY) == HapticEvent::SkillSupport);
    CHECK(TargetedCastCue(AT_SKILL_LIGHTNING) == HapticEvent::SkillCast);
    std::array<std::uint8_t, 12> data{0xC1, 12, 0x26, 0xFD};
    CHECK(IsItemUseFailure(data));
    CHECK_FALSE(IsItemUseFailure(std::span{data}.first(3)));
    CHECK_FALSE(IsItemUseFailure(std::span{data}.first(9))); // header declares 12 bytes
    data[1] = 9;
    CHECK(IsItemUseFailure(std::span{data}.first(9)));
    data[3] = 0xFF;
    CHECK_FALSE(IsItemUseFailure(std::span{data}.first(9))); // unrelated stats update
}

namespace
{
using namespace Core::Haptics::Combat;
using PatternSignature = std::vector<std::tuple<int, int, std::uint32_t, std::uint32_t>>;
PatternSignature Signature(const ControllerPhrase& p)
{
    PatternSignature out;
    for (unsigned i = 0; i < p.count; ++i)
    {
        const auto& beat = p.pulses[i];
        out.emplace_back(std::lround(100 * beat.lowFrequency), std::lround(100 * beat.highFrequency),
                         beat.durationMs, beat.delayBeforeMs);
    }
    return out;
}
}

TEST_CASE("Every present class and active skill binds to an authored controller score")
{
    std::set<PatternSignature> classTimbres;
    for (unsigned cls = CLASS_START; cls <= CLASS_END; ++cls)
    {
        INFO("Playable class " << cls);
        CHECK(classTimbres.insert(Signature(AttackPhrase(cls, AttackStyle::Unarmed, Phase::Contact))).second);
        std::set<PatternSignature> castPhrases;
        for (const auto& sk : Skills)
        {
            const auto p = SkillPhrase(cls, sk.id, Phase::Cast);
            REQUIRE(p.count > 0);
            CHECK(p.count <= p.pulses.size());
            if (!(sk.classMask & (1u << cls)))
                continue;
            INFO("Skill " << sk.id);
            CHECK(castPhrases.insert(Signature(p)).second);
        }
        CHECK(castPhrases.size() >= 20);
    }
    CHECK_FALSE(FindSkill(300)); // passive durability mastery, no cast
    CHECK_FALSE(FindSkill(150)); // monster skill, not a playable active ability
    CHECK_FALSE(FindSkill(65535));
}

TEST_CASE("Basic hand, blade, bow, staff, fist and mount paths keep their own hit envelopes")
{
    CHECK(StyleFromAnimation(PLAYER_ATTACK_SWORD_RIGHT1, true, false) == AttackStyle::DualRight);
    CHECK(StyleFromAnimation(PLAYER_ATTACK_SWORD_LEFT2, true, false) == AttackStyle::DualLeft);
    CHECK(StyleFromAnimation(PLAYER_ATTACK_SWORD_RIGHT2, false, true) == AttackStyle::Staff);
    CHECK(StyleFromAnimation(PLAYER_ATTACK_SWORD_RIGHT2, false, false) == AttackStyle::SwordRight);
    CHECK(StyleFromAnimation(PLAYER_ATTACK_TWO_HAND_SWORD_TWO, false, false) == AttackStyle::Runeblade);
    CHECK(StyleFromAnimation(PLAYER_ATTACK_FIST, false, false) == AttackStyle::Unarmed);
    CHECK(StyleFromAnimation(PLAYER_ATTACK_RIDE_CROSSBOW, false, false) == AttackStyle::MountedCrossbow);
    CHECK(StyleFromAnimation(PLAYER_FENRIR_ATTACK_SPEAR, false, false) == AttackStyle::FenrirSpear);
    CHECK(StyleFromAnimation(PLAYER_RAGE_FENRIR_ATTACK_RIGHT, false, false) == AttackStyle::MountedGauntlet);
    CHECK(StyleFromAnimation(PLAYER_ATTACK_RIDE_HORSE_SWORD, false, false) == AttackStyle::DarkHorse);
    CHECK(StyleFromAnimation(PLAYER_SKILL_HELL, false, false) == AttackStyle::Unidentified);
    CHECK(Signature(AttackPhrase(CLASS_DARK, AttackStyle::DualRight, Phase::Contact)) !=
          Signature(AttackPhrase(CLASS_DARK, AttackStyle::DualLeft, Phase::Contact)));
    CHECK(Signature(AttackPhrase(CLASS_DARK, AttackStyle::DualRight, Phase::Contact)) !=
          Signature(AttackPhrase(CLASS_DARK, AttackStyle::Greatsword, Phase::Contact)));
    CHECK(Signature(AttackPhrase(CLASS_ELF, AttackStyle::Bow, Phase::Contact)) !=
          Signature(AttackPhrase(CLASS_ELF, AttackStyle::Crossbow, Phase::Contact)));
    CHECK(Signature(AttackPhrase(CLASS_KNIGHT, AttackStyle::SwordRight, Phase::Contact, 1)) !=
          Signature(AttackPhrase(CLASS_KNIGHT, AttackStyle::SwordRight, Phase::Contact, 0)));
}

TEST_CASE("Spells with a shared class or skill ID differ in motors, note count and spacing")
{
    const auto fireWizard = SkillPhrase(CLASS_WIZARD, 4, Phase::Cast);
    const auto fireSummon = SkillPhrase(CLASS_SUMMONER, 4, Phase::Cast);
    const auto lightning  = SkillPhrase(CLASS_WIZARD, 3, Phase::Cast);
    CHECK(Signature(fireWizard) != Signature(fireSummon));
    CHECK(Signature(fireWizard) != Signature(lightning));
    CHECK(Signature(SkillPhrase(CLASS_HIGHELF, 235, Phase::Cast)) != Signature(SkillPhrase(CLASS_HIGHELF, 24, Phase::Cast)));
    CHECK(Signature(SkillPhrase(CLASS_HIGHELF, 414, Phase::Cast)) != Signature(SkillPhrase(CLASS_HIGHELF, 418, Phase::Cast)));
    CHECK(Signature(SkillPhrase(CLASS_RAGEFIGHTER, 260, Phase::Cast)) != Signature(SkillPhrase(CLASS_RAGEFIGHTER, 261, Phase::Cast)));
    CHECK(Signature(SkillPhrase(CLASS_DARK_LORD, 61, Phase::Cast)) != Signature(SkillPhrase(CLASS_DARK_LORD, 62, Phase::Cast)));
    CHECK(Signature(SkillPhrase(CLASS_BLADEMASTER, 43, Phase::Cast)) != Signature(SkillPhrase(CLASS_BLADEMASTER, 42, Phase::Cast)));
    CHECK(Signature(SkillPhrase(CLASS_DUELMASTER, 55, Phase::Cast)) != Signature(SkillPhrase(CLASS_DUELMASTER, 237, Phase::Cast)));
    CHECK(Signature(SkillPhrase(CLASS_DIMENSIONMASTER, 214, Phase::Cast)) != Signature(SkillPhrase(CLASS_DIMENSIONMASTER, 455, Phase::Cast)));
}

TEST_CASE("Local result correlation isolates class, exact target and impact versus cast")
{
    Feedback f;
    f.SetActor(24, CLASS_ELF);
    f.RequestBasic(300, AttackStyle::Crossbow, 100);
    CHECK_FALSE(f.ConfirmedDamage(301, true, 0, false, 121).attributed);
    const auto bow = f.ConfirmedDamage(300, true, 0, false, 147);
    REQUIRE(bow.attributed);
    CHECK(Signature(bow.phrase) == Signature(AttackPhrase(CLASS_ELF, AttackStyle::Crossbow, Phase::Contact)));
    CHECK_FALSE(f.ConfirmedDamage(300, true, 0, false, 151).attributed);

    f.SetActor(33, CLASS_RAGEFIGHTER);
    f.RequestSkill(261, 300, false, 200);
    const auto first = f.ConfirmedDamage(300, true, 1, true, 224);
    CHECK(Signature(first.phrase) == Signature(SkillPhrase(CLASS_RAGEFIGHTER, 261, Phase::Contact, 1)));
    CHECK(f.ConfirmedCast(261, 300, 237).count == 0);
    const auto second = f.ConfirmedDamage(300, true, 0, true, 341);
    CHECK(second.attributed);
    CHECK(second.phrase.count == 0); // streak does not replay a full score

    f.SetActor(34, CLASS_WIZARD);
    f.RequestSkill(3, 310, false, 400);
    CHECK(f.ConfirmedDamage(310, false, 0, false, 401).phrase.count == 0);
    CHECK(f.ConfirmedCast(3, 310, 420).count > 0); // a miss is not proof the cast failed
    CHECK(f.ConfirmedCast(3, 310, 448).count == 0); // duplicated notification
    CHECK(f.ConfirmedDamage(310, true, 2, false, 470).phrase.count == 0); // no second score after cast receipt
    CHECK_FALSE(f.ConfirmedDamage(310, true, 0, false, 5000).attributed);
    f.RequestBasic(320, AttackStyle::Staff, 5100);
    f.RequestSkill(4, 320, false, 5120);
    const auto ambiguous = f.ConfirmedDamage(320, true, 2, false, 5150);
    CHECK(ambiguous.attributed);
    CHECK(ambiguous.phrase.count == 0);
    CHECK(f.ConfirmedCast(4, 320, 5180).count > 0);
    f.RequestSkill(9, -1, true, 7000);
    const auto areaVictim = f.ConfirmedDamage(542, true, 2, false, 7020);
    CHECK(areaVictim.attributed);
    CHECK(areaVictim.phrase.count == 0);
    CHECK(f.ConfirmedCast(9, -1, 7050).count > 0);
}

TEST_CASE("Charge checkpoints, own teleport, and the Dark Raven do not masquerade as ordinary hits")
{
    Feedback f;
    f.SetActor(12, CLASS_GRANDMASTER);
    CHECK(f.NovaStage(58, 1, 100).count == 0);
    CHECK(f.ConfirmedCast(58, -1, 120).count > 0);
    CHECK(f.NovaStage(58, 1, 150).count == 1);
    CHECK(f.NovaStage(58, 2, 650).count == 0);
    CHECK(f.NovaStage(58, 5, 2250).count == 1);
    CHECK(f.NovaStage(58, 5, 2251).count == 0);
    CHECK(f.ConfirmedCast(40, 12, 2300).count > 0);
    CHECK(f.NovaStage(58, 9, 4300).count == 0);
    f.RequestTeleport(21, 23, 2, 5000);
    CHECK(f.OwnTeleport(21, 23, 3, 5001).count == 0);
    f.RequestTeleport(21, 23, 2, 5002);
    CHECK(f.OwnTeleport(21, 23, 2, 5030).count == 2);
    CHECK(f.OwnTeleport(21, 23, 2, 5031).count == 0);
    f.SetActor(4, CLASS_LORDEMPEROR);
    f.RequestSkill(66, 502, false, 6000);
    CHECK(Signature(f.ConfirmedCast(60, 502, 6030)) == Signature(SkillPhrase(CLASS_LORDEMPEROR, 66, Phase::Cast)));
    CHECK(Signature(f.PetAttack(501, true, 7000)) == Signature(AttackPhrase(CLASS_LORDEMPEROR, AttackStyle::RavenArea, Phase::Cast)));
    CHECK(f.PetAttack(502, false, 7020).count == 0); // secondary 0xA8 in the same range attack
    const auto pet = f.ConfirmedDamage(502, true, 1, false, 7050);
    CHECK(pet.attributed);
    CHECK(pet.phrase.count == 0);
    f.Reset();
    CHECK_FALSE(f.ConfirmedDamage(502, true, 1, false, 7055).attributed);
}

TEST_CASE("Custom combat phrases reach the same deadline, motor scaling, settings and landmark priority")
{
    const auto frost = SkillPhrase(CLASS_GRANDMASTER, 39, Phase::Cast);
    FakeHapticOutput out;
    HapticScheduler gamepad(out);
    REQUIRE(gamepad.PublishCombat(frost, 100));
    REQUIRE(out.calls.size() == 1);
    CHECK(out.calls[0].durationMs == frost.pulses[0].durationMs);
    CHECK(out.calls[0].high == static_cast<unsigned>(std::lround(frost.pulses[0].highFrequency * .70f * 65535)));
    const auto secondAt = 100 + frost.pulses[0].durationMs + frost.pulses[1].delayBeforeMs;
    gamepad.Update(secondAt - 1);
    CHECK(out.stopCount > 0);
    gamepad.Update(secondAt);
    CHECK(out.calls.size() == 2);
    REQUIRE(gamepad.Publish(HapticEvent::BossDefeated, secondAt + 1));
    CHECK_FALSE(gamepad.PublishCombat(frost, secondAt + 2));
    HapticSettings settings;
    settings.combatEnabled = false;
    gamepad.SetSettings(settings);
    CHECK_FALSE(gamepad.PublishCombat(frost, secondAt + 1000));
    CHECK(gamepad.Publish(HapticEvent::LevelUp, secondAt + 1200));
    FakeHapticOutput phone;
    HapticScheduler handset(phone, HapticSurface::Handset);
    CHECK_FALSE(handset.PublishCombat(frost, 100));
    CHECK(phone.calls.empty());
}

TEST_CASE("Immediate controller results replace speculative taps without a ghost pulse")
{
    FakeHapticOutput out;
    HapticScheduler s(out);
    CHECK(s.Publish(HapticEvent::InputAcknowledged, 100));
    CHECK(out.calls.empty());
    s.MarkCombatIntent(107);
    s.Update(125);
    CHECK(out.calls.empty());
    CHECK_FALSE(s.Publish(HapticEvent::InputAcknowledged, 128)); // either order in a frame
    REQUIRE(s.Publish(HapticEvent::Confirmed, 400));
    REQUIRE(s.Publish(HapticEvent::PurchaseSucceeded, 411));
    REQUIRE(out.calls.size() == 1);
    CHECK(out.calls[0].durationMs == 28);
    s.Update(434);
    CHECK(out.calls.size() == 1);
    s.Stop();
    REQUIRE(s.Publish(HapticEvent::InputAcknowledged, 1000));
    s.Update(1022);
    REQUIRE(out.calls.size() == 2);
    CHECK(out.calls[1].durationMs == 16);
}

TEST_CASE("A nearly missed beat is skipped instead of sending a four-millisecond rumble")
{
    FakeHapticOutput out;
    HapticScheduler s(out);
    REQUIRE(s.Publish(HapticEvent::PurchaseSucceeded, 100));
    s.Update(130);
    s.Update(210); // 4 ms remain in the second beat (172-214)
    CHECK(out.calls.size() == 1);
    s.Update(280);
    CHECK(out.calls.size() == 1);
}

TEST_CASE("Boss plus level replaces its last beat in either order without adding motor-on time")
{
    for (bool levelFirst : {false, true})
    {
        FakeHapticOutput out;
        HapticScheduler s(out);
        if (levelFirst)
        {
            REQUIRE(s.Publish(HapticEvent::LevelUp, 100));
            CHECK(out.calls.empty());
        }
        REQUIRE(s.Publish(HapticEvent::BossDefeated, 100));
        if (!levelFirst)
            REQUIRE(s.Publish(HapticEvent::LevelUp, 100));
        CHECK_FALSE(s.Publish(HapticEvent::LevelUp, 101));
        CHECK_FALSE(s.Publish(HapticEvent::PurchaseSucceeded, 250));
        s.Update(281);
        s.Update(447);
        s.Update(562);
        REQUIRE(out.calls.size() == 4);
        CHECK(out.calls[0].durationMs == 106);
        CHECK(out.calls[1].durationMs == 70);
        CHECK(out.calls[2].durationMs == 49);
        CHECK(out.calls[3].durationMs == 43);
        CHECK(out.calls[3].high > out.calls[2].high);
        s.Update(605);
        CHECK(out.stopCount >= 1);
    }

    FakeHapticOutput out;
    HapticScheduler s(out);
    CHECK(s.Publish(HapticEvent::LevelUp, 100));
    s.Update(122);
    REQUIRE(out.calls.size() == 1);
    CHECK(out.calls[0].durationMs == 38); // standalone shared upgrade is unchanged
}

TEST_CASE("Completed streaks do not mask a new local skill on the same target")
{
    Feedback f;
    f.SetActor(5, CLASS_RAGEFIGHTER);
    f.RequestSkill(261, 124, false, 100);
    CHECK(f.ConfirmedCast(261, 124, 140).count > 0);
    CHECK(f.ConfirmedDamage(124, true, 0, true, 163).phrase.count == 0);
    CHECK(f.ConfirmedDamage(124, true, 0, true, 182, true).phrase.count == 0);
    f.RequestSkill(262, 124, false, 200);
    const auto next = f.ConfirmedDamage(124, true, 1, true, 246);
    REQUIRE(next.phrase.count > 0);
    CHECK(next.phrase.key == SkillPhrase(CLASS_RAGEFIGHTER, 262, Phase::Contact, 1).key);
    CHECK(f.ConfirmedCast(262, 124, 261).count == 0);
    CHECK(f.ConfirmedDamage(124, true, 1, true, 277, true).phrase.count == 0);

    f.RequestSkill(261, 124, false, 350);
    f.RequestSkill(262, 124, false, 356); // no final evidence; still ambiguous
    CHECK(f.ConfirmedDamage(124, true, 0, true, 361).phrase.count == 0);
}

TEST_CASE("Handset rumble loss mid-pattern stops output and does not replay stale pulses on reconnect")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);
    REQUIRE(scheduler.Publish(HapticEvent::PurchaseSucceeded, 100.0));
    REQUIRE(output.calls.size() == 1);

    output.supported = false;
    scheduler.Update(120.0);
    CHECK(output.stopCount == 1);
    CHECK(output.calls.size() == 1);

    // Advance across the second beat window while disconnected; no calls may be emitted.
    scheduler.Update(210.0);
    CHECK(output.calls.size() == 1);

    // Reconnect before the second beat would have ended; stale pre-disconnect pulses must not replay.
    output.supported = true;
    scheduler.Update(220.0);
    CHECK(output.calls.size() == 1);

    // Fresh events after reconnect work normally.
    REQUIRE(scheduler.Publish(HapticEvent::Confirmed, 300.0));
    REQUIRE(output.calls.size() == 2);
    CHECK(output.calls.back().durationMs == 35);
}

TEST_CASE("Handset pulse queue caps 500-event bursts and retains higher-priority cues")
{
    FakeHapticOutput output;
    HapticScheduler  scheduler(output, HapticSurface::Handset);
    REQUIRE(scheduler.Publish(HapticEvent::Died, 0.0));
    REQUIRE(output.calls.size() == 1);
    const auto diedLow  = output.calls[0].low;
    const auto diedHigh = output.calls[0].high;

    for (int i = 0; i < 500; ++i)
    {
        REQUIRE(scheduler.Publish(HapticEvent::PurchaseSucceeded, static_cast<double>(i) * 0.25));
    }

    // While Died (300 ms, priority 100) is active, lower-priority bursts must not evict or override it.
    scheduler.Update(150.0);
    CHECK(output.calls.back().low == diedLow);
    CHECK(output.calls.back().high == diedHigh);

    // After Died ends at t=300, a new high-priority cue still preempts any remaining burst pulses.
    REQUIRE(scheduler.Publish(HapticEvent::Injured, 300.0));
    CHECK(output.calls.back().low == doctest::Approx(0.65 * 0.70 * 65535).epsilon(0.001));
    CHECK(output.calls.back().high == doctest::Approx(0.25 * 0.70 * 65535).epsilon(0.001));
}

TEST_CASE("Promoted LevelUp clears pairing state so BossDefeated 22 to 36 ms later does not fuse twice")
{
    FakeHapticOutput out;
    HapticScheduler  s(out);
    REQUIRE(s.Publish(HapticEvent::LevelUp, 100.0));
    CHECK(out.calls.empty());

    // Promote standalone LevelUp at EarlyCueDelayMs (22 ms).
    s.Update(122.0);
    REQUIRE(out.calls.size() == 1);
    CHECK(out.calls[0].durationMs == 38);

    // BossDefeated arrives 30 ms after LevelUp (inside BossLevelPairMs = 36 ms).
    REQUIRE(s.Publish(HapticEvent::BossDefeated, 130.0));
    s.Update(311.0);
    s.Update(477.0);
    s.Update(592.0);
    s.Update(635.0);

    // Expect 1 promoted LevelUp beat + 3 standard BossDefeated beats (106, 70, 92 ms), not 5 fused calls.
    REQUIRE(out.calls.size() == 4);
    CHECK(out.calls[1].durationMs == 106);
    CHECK(out.calls[2].durationMs == 70);
    CHECK(out.calls[3].durationMs == 92);
    CHECK(out.stopCount >= 1);
}

TEST_CASE("ConfirmedCast breaks equal-timestamp ties across the intent ring wrap using serial")
{
    Feedback f;
    f.SetActor(34, CLASS_WIZARD);
    for (int i = 0; i < 15; ++i)
        f.RequestBasic(300 + i, AttackStyle::Staff, 100);

    // Slots 15 (serial 16) and 0 (serial 17) share the same timestamp across the 16-slot wrap.
    f.RequestSkill(3, 310, false, 1000);
    f.RequestSkill(3, 310, false, 1000);

    const auto hit = f.ConfirmedDamage(310, true, 0, false, 1020);
    REQUIRE(hit.attributed);
    REQUIRE(hit.phrase.count > 0);
    CHECK(f.ConfirmedCast(3, 310, 1025).count == 0);
}
