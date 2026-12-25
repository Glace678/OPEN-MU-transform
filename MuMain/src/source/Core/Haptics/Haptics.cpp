#include "Core/Haptics/Haptics.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace Core::Haptics
{
namespace
{
constexpr std::uint32_t MaximumPulseMs       = 500;
constexpr std::uint32_t MaximumPatternMs     = 1000;
constexpr float         MaximumStrength      = 1.0f;
constexpr std::size_t   MaximumHandsetPulses = 32;
constexpr std::uint32_t MinimumNewPulseMs    = 12;
constexpr double        EarlyCueDelayMs = 22;
constexpr double        EarlyCueExpiryMs = 85;
constexpr double        BossLevelPairMs = 36;
constexpr double        RegularBudgetRefill = .19;

bool IsEarlyCue(HapticEvent event)
{
    return event == HapticEvent::InputAcknowledged || event == HapticEvent::Confirmed || event == HapticEvent::LevelUp;
}

constexpr auto CueKey(HapticEvent event) { return static_cast<std::uint32_t>(event); }

int FuseBossLevelTail(ControllerPhrase& voice)
{
    // Split the existing 92 ms bright tail into 49 + 43 ms. The level-up
    // signature adds silence and a brighter last beat, not more motor-on time.
    if (voice.count != 3 || voice.pulses[2].durationMs != 92)
        return 0;
    voice.pulses[2].lowFrequency = .14f;
    voice.pulses[2].highFrequency = .51f;
    voice.pulses[2].durationMs = 49;
    voice.pulses[3] = {.26f, .63f, 43, 66};
    voice.count = 4;
    return 66;
}

ControllerPhrase MakeControllerPhrase(HapticEvent event)
{
    const auto& pattern = HapticScheduler::PatternFor(event);
    ControllerPhrase phrase;
    if (pattern.pulses.size() > phrase.pulses.size())
        return phrase;
    phrase.count = static_cast<std::uint8_t>(pattern.pulses.size());
    phrase.key = CueKey(event);
    phrase.priority = pattern.priority;
    phrase.repeatMs = pattern.repeatMs;
    std::copy(pattern.pulses.begin(), pattern.pulses.end(), phrase.pulses.begin());
    return phrase;
}

HapticPattern MakePattern(HapticCategory category, int priority, std::initializer_list<HapticPulse> pulses)
{
    return {category, priority, pulses};
}

const std::array<HapticPattern, 18> HandsetPatterns = {
    MakePattern(HapticCategory::UserInterface, 10, {{0.00f, 0.12f, 18, 0}}),
    MakePattern(HapticCategory::UserInterface, 10, {{0.00f, 0.18f, 22, 0}}),
    MakePattern(HapticCategory::UserInterface, 20, {{0.10f, 0.25f, 35, 0}}),
    MakePattern(HapticCategory::UserInterface, 20, {{0.18f, 0.06f, 45, 0}}),
    MakePattern(HapticCategory::Transaction, 30, {{0.12f, 0.24f, 40, 0}}),
    MakePattern(HapticCategory::Transaction, 30, {{0.12f, 0.24f, 40, 0}}),
    MakePattern(HapticCategory::Transaction, 70,
                {
                    {0.25f, 0.45f, 55, 0},
                    {0.15f, 0.35f, 45, 55},
                }),
    MakePattern(HapticCategory::Transaction, 60, {{0.20f, 0.35f, 55, 0}}),
    MakePattern(HapticCategory::Transaction, 80, {{0.45f, 0.12f, 160, 0}}),
    MakePattern(HapticCategory::Combat, 40, {{0.18f, 0.32f, 45, 0}}),
    MakePattern(HapticCategory::Combat, 75, {{0.55f, 0.68f, 95, 0}}),
    MakePattern(HapticCategory::Combat, 80, {{0.70f, 0.80f, 120, 0}}),
    MakePattern(HapticCategory::Combat, 85, {{0.65f, 0.25f, 110, 0}}),
    MakePattern(HapticCategory::Combat, 100, {{0.75f, 0.55f, 300, 0}}),
    MakePattern(HapticCategory::Combat, 90, {{0.70f, 0.50f, 220, 0}}),
    MakePattern(HapticCategory::UserInterface, 15, {{0.25f, 0.35f, 80, 0}}),
    MakePattern(HapticCategory::UserInterface, 15, {{0.45f, 0.45f, 500, 0}}),
    MakePattern(HapticCategory::UserInterface, 1, {{0.06f, 0.14f, 18, 0}}),
};

const std::array<HapticPattern, static_cast<std::size_t>(HapticEvent::Count)> ControllerPatterns = {{
#define MU_GAMEPAD_CUE(name, group, priority, cooldown, ...) {HapticCategory::group, priority, {__VA_ARGS__}, cooldown},
#include "Core/Haptics/GamepadScore.inc"
#undef MU_GAMEPAD_CUE
}};

// Mobile builds are touch-only. Keep the old phone feedback for refinements
// of previous events and keep newly instrumented controller-only events silent.
std::optional<HapticEvent> HandsetEquivalent(HapticEvent event)
{
    using E = HapticEvent;
    if (static_cast<unsigned>(event) < HandsetPatterns.size())
        return event;
    switch (event)
    {
        case E::RareLoot:
        case E::CoinPickedUp: return E::ItemPickedUp;
        case E::ItemMoved:
        case E::ItemEquipped: return E::ItemDropped;
        case E::ItemSold:
        case E::ItemRepaired:
        case E::CraftSucceeded: return E::TransactionSucceeded;
        case E::QuestCompleted: return E::Confirmed;
        default: return std::nullopt;
    }
}

std::size_t Index(HapticEvent event)
{
    return static_cast<std::size_t>(event);
}

std::uint16_t ToMotorValue(float strength, float intensity)
{
    const float scaled = std::clamp(strength * intensity, 0.0f, MaximumStrength);
    return static_cast<std::uint16_t>(std::lround(scaled * std::numeric_limits<std::uint16_t>::max()));
}

template <typename Pulse>
bool IsEvictableBefore(const Pulse& candidate, const Pulse& incumbent, double nowMs)
{
    if (candidate.priority != incumbent.priority)
        return candidate.priority < incumbent.priority;
    const bool candidateActive = candidate.startsAtMs <= nowMs && candidate.endsAtMs > nowMs;
    const bool incumbentActive = incumbent.startsAtMs <= nowMs && incumbent.endsAtMs > nowMs;
    if (candidateActive != incumbentActive)
        return !candidateActive;
    return candidate.endsAtMs < incumbent.endsAtMs;
}

template <typename Pulse>
void EnqueueHandsetPulse(std::vector<Pulse>& pulses, const Pulse& pulse, double nowMs)
{
    if (pulses.size() < MaximumHandsetPulses)
    {
        pulses.push_back(pulse);
        return;
    }

    auto victim = std::min_element(pulses.begin(), pulses.end(), [nowMs](const Pulse& lhs, const Pulse& rhs) {
        return IsEvictableBefore(lhs, rhs, nowMs);
    });
    if (victim != pulses.end() && IsEvictableBefore(*victim, pulse, nowMs))
        *victim = pulse;
}

template <typename Pulse>
void SampleHandsetOutput(const std::vector<Pulse>& pulses, double sampleMs, int& priority, float& low, float& high)
{
    priority = std::numeric_limits<int>::min();
    low      = 0.0f;
    high     = 0.0f;
    for (const Pulse& pulse : pulses)
    {
        if (pulse.startsAtMs <= sampleMs && pulse.endsAtMs > sampleMs)
            priority = std::max(priority, pulse.priority);
    }
    for (const Pulse& pulse : pulses)
    {
        if (pulse.priority == priority && pulse.startsAtMs <= sampleMs && pulse.endsAtMs > sampleMs)
        {
            low  = std::max(low, pulse.lowFrequency);
            high = std::max(high, pulse.highFrequency);
        }
    }
}
}

HapticScheduler::HapticScheduler(IHapticOutput& output, HapticSurface surface) : m_surface(surface), m_output(output) {}

void HapticScheduler::SetSettings(const HapticSettings& settings)
{
    const HapticSettings previous = m_settings;
    m_settings                    = settings;
    m_settings.intensityPercent   = std::clamp(m_settings.intensityPercent, 0, 100);
    const bool categoryDisabled   = (previous.combatEnabled && !m_settings.combatEnabled) ||
                                  (previous.uiEnabled && !m_settings.uiEnabled) ||
                                  (previous.transactionEnabled && !m_settings.transactionEnabled);
    if ((previous.enabled && !m_settings.enabled) || m_settings.intensityPercent == 0 || categoryDisabled)
    {
        Stop();
    }
}

bool HapticScheduler::Publish(HapticEvent event, double nowMs)
{
    if (Index(event) >= Index(HapticEvent::Count) || !std::isfinite(nowMs))
        return false;
    if (m_surface == HapticSurface::Controller)
        return PublishController(event, nowMs);
    auto phoneEvent = HandsetEquivalent(event);
    return phoneEvent && PublishHandset(*phoneEvent, nowMs);
}

bool HapticScheduler::PublishHandset(HapticEvent event, double nowMs)
{
    if (!m_settings.enabled || m_settings.intensityPercent <= 0 || !m_output.SupportsRumble())
    {
        return false;
    }

    const HapticPattern& pattern     = HandsetPatterns.at(Index(event));
    const bool           isTestPulse = event == HapticEvent::ShortTest || event == HapticEvent::LongTest;
    if ((!isTestPulse && !IsCategoryEnabled(pattern.category)) || IsRateLimited(event, nowMs))
    {
        return false;
    }

    std::erase_if(m_pulses, [nowMs](const ScheduledPulse& pulse) { return pulse.endsAtMs <= nowMs; });

    double       cursorMs      = nowMs;
    const double patternEndsAt = nowMs + MaximumPatternMs;
    for (const HapticPulse& pulse : pattern.pulses)
    {
        cursorMs += pulse.delayBeforeMs;
        const std::uint32_t duration = std::min(pulse.durationMs, MaximumPulseMs);
        const double        endsAt   = std::min(cursorMs + duration, patternEndsAt);
        if (endsAt > cursorMs)
        {
            EnqueueHandsetPulse(
                m_pulses,
                ScheduledPulse{
                    cursorMs,
                    endsAt,
                    std::clamp(pulse.lowFrequency, 0.0f, MaximumStrength),
                    std::clamp(pulse.highFrequency, 0.0f, MaximumStrength),
                    pattern.priority,
                },
                nowMs);
        }
        cursorMs = endsAt;
        if (cursorMs >= patternEndsAt)
            break;
    }

    m_lastPublished[static_cast<std::uint32_t>(event)] = nowMs;
    Update(nowMs);
    return true;
}

void HapticScheduler::Update(double nowMs)
{
    if (!std::isfinite(nowMs))
        return;
    if (m_surface == HapticSurface::Controller)
        UpdateController(nowMs);
    else
        UpdateHandset(nowMs);
}

void HapticScheduler::UpdateHandset(double nowMs)
{
    if (!ReadyForController())
    {
        m_pulses.clear();
        EndOutput();
        return;
    }

    std::erase_if(m_pulses, [nowMs](const ScheduledPulse& pulse) { return pulse.endsAtMs <= nowMs; });

    int   activePriority = 0;
    float low            = 0.0f;
    float high           = 0.0f;
    SampleHandsetOutput(m_pulses, nowMs, activePriority, low, high);
    if (low == 0.0f && high == 0.0f)
    {
        EndOutput();
        return;
    }

    double     nextChangeMs     = std::numeric_limits<double>::infinity();
    const auto considerChangeAt = [&](double candidateMs) {
        if (candidateMs <= nowMs || candidateMs >= nextChangeMs)
            return;

        int   candidatePriority = 0;
        float candidateLow      = 0.0f;
        float candidateHigh     = 0.0f;
        SampleHandsetOutput(m_pulses, candidateMs, candidatePriority, candidateLow, candidateHigh);
        if (candidatePriority != activePriority || candidateLow != low || candidateHigh != high)
            nextChangeMs = candidateMs;
    };
    for (const ScheduledPulse& pulse : m_pulses)
    {
        considerChangeAt(pulse.startsAtMs);
        considerChangeAt(pulse.endsAtMs);
    }

    const float         intensity = m_settings.intensityPercent / 100.0f;
    const std::uint16_t lowValue  = ToMotorValue(low, intensity);
    const std::uint16_t highValue = ToMotorValue(high, intensity);
    const double remainingMs      = std::isfinite(nextChangeMs) ? std::max(1.0, std::ceil(nextChangeMs - nowMs)) : 1.0;
    if (m_outputActive && lowValue == m_lastLow && highValue == m_lastHigh && m_outputScheduledUntilMs >= nextChangeMs)
        return;

    m_output.Play(lowValue, highValue, static_cast<std::uint32_t>(remainingMs));
    m_outputActive           = true;
    m_lastLow                = lowValue;
    m_lastHigh               = highValue;
    m_outputScheduledUntilMs = nowMs + remainingMs;
}

bool HapticScheduler::ReadyForController() const
{
    return m_settings.enabled && m_settings.intensityPercent > 0 && m_output.SupportsRumble();
}

bool HapticScheduler::CanRepeat(const ControllerPhrase& phrase, double nowMs) const
{
    const auto last = m_lastPublished.find(phrase.key);
    return last == m_lastPublished.end() || nowMs - last->second >= phrase.repeatMs;
}

void HapticScheduler::MarkCombatIntent(double nowMs)
{
    if (m_surface != HapticSurface::Controller || !std::isfinite(nowMs))
        return;
    m_combatIntentAt = nowMs;
    if (m_earlyCue && m_earlyCue->event == HapticEvent::InputAcknowledged)
        m_earlyCue.reset();
}

bool HapticScheduler::PublishController(HapticEvent event, double nowMs)
{
    if (event == HapticEvent::InputAcknowledged && m_combatIntentAt &&
        nowMs >= *m_combatIntentAt && nowMs - *m_combatIntentAt < EarlyCueDelayMs)
        return false; // real local action on this frame, not a second button cue
    const bool isTest = event == HapticEvent::ShortTest || event == HapticEvent::LongTest;
    if (!ReadyForController() || (!isTest && !IsCategoryEnabled(PatternFor(event).category)))
        return false;
    auto phrase = MakeControllerPhrase(event);
    if (!phrase.count || !CanRepeat(phrase, nowMs))
        return false;

    if (event == HapticEvent::LevelUp)
    {
        if (m_voice && m_voice->key == CueKey(HapticEvent::BossDefeated) &&
            nowMs >= m_voiceStart && nowMs - m_voiceStart <= BossLevelPairMs)
        {
            const int extraRest = FuseBossLevelTail(*m_voice);
            if (!extraRest)
                return false;
            m_voiceEnd += extraRest;
            m_lastPublished[phrase.key] = nowMs;
            m_levelRequestAt.reset();
            return true;
        }
        m_levelRequestAt = nowMs; // even if another sound currently owns the motors
    }

    if (IsEarlyCue(event))
    {
        if (m_voice && nowMs < m_voiceEnd && phrase.priority <= m_voice->priority)
            return false;
        if (m_earlyCue && nowMs - m_earlyCue->requestedAt <= EarlyCueExpiryMs &&
            phrase.priority <= PatternFor(m_earlyCue->event).priority)
            return false;
        m_earlyCue = EarlyCue{event, nowMs};
        return true;
    }

    const bool boss = event == HapticEvent::BossDefeated;
    const bool paired = boss && m_settings.uiEnabled && m_levelRequestAt &&
                        nowMs >= *m_levelRequestAt && nowMs - *m_levelRequestAt <= BossLevelPairMs &&
                        FuseBossLevelTail(phrase) > 0;
    if (!AdmitController(phrase, nowMs, boss || event == HapticEvent::Died, true))
        return false;
    if (paired)
    {
        m_lastPublished[CueKey(HapticEvent::LevelUp)] = nowMs;
        m_levelRequestAt.reset();
    }
    return true;
}

bool HapticScheduler::PublishCombat(const ControllerPhrase& phrase, double nowMs)
{
    if (m_surface != HapticSurface::Controller || phrase.key < 0x10000000u)
        return false;
    ControllerPhrase calibrated = phrase;
    const int percent = m_settings.intensityPercent;
    if (percent > 0 && percent < 70 && calibrated.motorAnchor < calibrated.count &&
        calibrated.motorAnchor < calibrated.pulses.size())
    {
        auto& pulse = calibrated.pulses[calibrated.motorAnchor];
        const float peak = (std::max)(pulse.lowFrequency, pulse.highFrequency);
        if (peak > 0.f && peak <= 1.f && pulse.durationMs > 0)
        {
            // Folded motors need a starting impulse. Raise one authored anchor only;
            // retain its low/high ratio, all rests, and the unmodified 70% response.
            const float floor40 = (std::min)(.70f * peak, .25f + .10f * peak);
            const float at40 = (std::max)(.40f * peak, floor40);
            const float target = percent <= 40 ? at40 * percent / 40.f :
                at40 + (.70f * peak - at40) * (percent - 40) / 30.f;
            const float gain = target / (peak * (percent / 100.f));
            pulse.lowFrequency *= gain;
            pulse.highFrequency *= gain;
            const unsigned floorMs = 88u - 48u * (std::max)(0, percent - 40) / 30u;
            pulse.durationMs = (std::max)(pulse.durationMs, floorMs);
        }
    }
    // Budget admission must charge the real calibrated motor-on time.
    return AdmitController(calibrated, nowMs, false, false);
}

bool HapticScheduler::AdmitController(const ControllerPhrase& phrase, double nowMs, bool landmark, bool bypassCategory)
{
    if (!std::isfinite(nowMs) || !ReadyForController() || (!bypassCategory && !m_settings.combatEnabled) ||
        !phrase.count || phrase.count > phrase.pulses.size())
        return false;
    if (!CanRepeat(phrase, nowMs))
        return false;
    if (m_voice && nowMs < m_voiceEnd && phrase.priority <= m_voice->priority)
        return false;

    // Milliseconds of motor-on time, not the span including rests. Refill at
    // 19% regular and 8% reserve. Only boss victory and death may use reserve.
    const double elapsed = m_budgetTime ? (std::max)(0.0, nowMs - *m_budgetTime) : 0.0;
    m_budgetTime = nowMs;
    m_regularBudget = (std::min)(310.0, m_regularBudget + elapsed * RegularBudgetRefill);
    m_landmarkBudget = (std::min)(300.0, m_landmarkBudget + elapsed * .08);
    double cost = 0, duration = 0;
    for (unsigned i = 0; i < phrase.count; ++i)
    {
        const auto& pulse = phrase.pulses[i];
        if (!pulse.durationMs || pulse.durationMs > MaximumPulseMs || pulse.delayBeforeMs > MaximumPatternMs ||
            !std::isfinite(pulse.lowFrequency) || !std::isfinite(pulse.highFrequency))
            return false;
        cost += pulse.durationMs;
        duration += pulse.durationMs + pulse.delayBeforeMs;
    }
    ControllerPhrase admitted = phrase;
    if (phrase.key == CueKey(HapticEvent::Injured) && m_regularBudget < cost && m_regularBudget >= 54.0)
    {
        // A distinctly heavy hurt cue is more useful than spending nothing
        // after a combo burst. Shorten this one note; never exceed the bank.
        admitted.count = 1;
        admitted.pulses[0].durationMs = 54;
        admitted.pulses[0].delayBeforeMs = 0;
        cost = duration = 54.0;
    }
    if (duration > MaximumPatternMs || cost > m_regularBudget + (landmark ? m_landmarkBudget : 0.0))
        return false;
    const double fromMain = (std::min)(cost, m_regularBudget);
    m_regularBudget -= fromMain;
    m_landmarkBudget -= cost - fromMain;
    if (m_earlyCue && phrase.priority >= PatternFor(m_earlyCue->event).priority)
        m_earlyCue.reset();
    m_voice = admitted;
    m_voiceStart = nowMs;
    m_voiceEnd = nowMs + duration;
    m_lastPublished[phrase.key] = nowMs;
    UpdateController(nowMs);
    return true;
}

void HapticScheduler::EndOutput()
{
    if (m_outputActive)
        m_output.Stop();
    m_outputActive = false;
    m_lastLow = m_lastHigh = 0;
    m_outputScheduledUntilMs = 0;
}

void HapticScheduler::UpdateController(double nowMs)
{
    if ((m_voice || m_earlyCue) && !ReadyForController())
    {
        m_voice.reset();
        m_earlyCue.reset();
        m_levelRequestAt.reset();
        m_combatIntentAt.reset();
        EndOutput();
        return;
    }
    if (m_voice && nowMs >= m_voiceEnd)
    {
        m_voice.reset();
        EndOutput();
    }
    if (m_earlyCue && nowMs >= m_earlyCue->requestedAt + EarlyCueDelayMs)
    {
        const auto early = *m_earlyCue;
        m_earlyCue.reset(); // no replay after a stall, rejection, or preemption
        if (early.event == HapticEvent::LevelUp)
            m_levelRequestAt.reset();
        if (nowMs - early.requestedAt <= EarlyCueExpiryMs && IsCategoryEnabled(PatternFor(early.event).category) &&
            AdmitController(MakeControllerPhrase(early.event), nowMs, false, true))
            return;
    }
    if (!m_voice)
        return;
    double start = m_voiceStart;
    for (unsigned i = 0; i < m_voice->count; ++i)
    {
        const auto& pulse = m_voice->pulses[i];
        start += pulse.delayBeforeMs;
        if (nowMs < start)
            break;
        const double end = start + pulse.durationMs;
        if (nowMs < end)
        {
            // A slow frame may find only the last milliseconds of an unplayed
            // beat. Let the old hardware timeout stand instead of a tiny buzz.
            if ((!m_outputActive || m_outputScheduledUntilMs != end) && end - nowMs < MinimumNewPulseMs)
            {
                EndOutput();
                return;
            }
            const float intensity = m_settings.intensityPercent / 100.0f;
            const auto low = ToMotorValue(pulse.lowFrequency, intensity);
            const auto high = ToMotorValue(pulse.highFrequency, intensity);
            if (!m_outputActive || low != m_lastLow || high != m_lastHigh || end != m_outputScheduledUntilMs)
            {
                m_output.Play(low, high, static_cast<std::uint32_t>(std::ceil(end - nowMs)));
                m_lastLow = low;
                m_lastHigh = high;
                m_outputScheduledUntilMs = end;
                m_outputActive = true;
            }
            return;
        }
        start = end;
    }
    EndOutput(); // Authored rest, not a chance for low-priority UI to fill it.
}

void HapticScheduler::Stop()
{
    m_voice.reset();
    m_earlyCue.reset();
    m_levelRequestAt.reset();
    m_combatIntentAt.reset();
    // Keep thermal budgets across focus/device/settings changes.
    m_pulses.clear();
    m_lastPublished.clear();
    m_output.Stop();
    m_outputActive           = false;
    m_lastLow                = 0;
    m_lastHigh               = 0;
    m_outputScheduledUntilMs = 0.0;
}

const HapticPattern& HapticScheduler::PatternFor(HapticEvent event)
{
    return ControllerPatterns.at(Index(event));
}

bool HapticScheduler::IsCategoryEnabled(HapticCategory category) const
{
    switch (category)
    {
        case HapticCategory::UserInterface:
            return m_settings.uiEnabled;
        case HapticCategory::Combat:
            return m_settings.combatEnabled;
        case HapticCategory::Transaction:
            return m_settings.transactionEnabled;
    }

    return false;
}

bool HapticScheduler::IsRateLimited(HapticEvent event, double nowMs)
{
    const std::uint32_t limitMs = RateLimitMs(event);
    if (limitMs == 0)
        return false;

    const auto previous = m_lastPublished.find(static_cast<std::uint32_t>(event));
    return previous != m_lastPublished.end() && nowMs - previous->second < limitMs;
}

std::uint32_t HapticScheduler::RateLimitMs(HapticEvent event)
{
    switch (event)
    {
        case HapticEvent::FocusMoved:
            return 70;
        case HapticEvent::SettingChanged:
            return 55;
        case HapticEvent::InputAcknowledged:
            return 35;
        case HapticEvent::NormalHit:
            return 40;
        case HapticEvent::CriticalHit:
        case HapticEvent::HeavyHit:
        case HapticEvent::Injured:
            return 60;
        default:
            return 0;
    }
}
}
