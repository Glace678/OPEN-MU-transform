#include <doctest.h>
#include "Network/Server/ServerResultHapticPolicy.h"
#include "Network/Server/CombatHapticPolicy.h"
#include "Network/Server/GameplayCueTypes.h"

#include <cmath>
#include <limits>

#include "Core/Haptics/Haptics.h"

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
        CHECK(time - 100 <= 500);
        CHECK(phrase.repeatMs >= time - 100);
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
                for (const auto& pulse : HapticScheduler::PatternFor(e).pulses)
                    chargedRegular += pulse.durationMs;
    }
    CHECK(chargedRegular > 300);
    CHECK(chargedRegular <= 310 + 5000 * .22);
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
    CHECK(out.calls.size() == 3);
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
