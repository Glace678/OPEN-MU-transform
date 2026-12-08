#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace Core::Haptics
{
enum class HapticCategory
{
    UserInterface,
    Combat,
    Transaction,
};

enum class HapticEvent
{
#define MU_GAMEPAD_CUE(name, ...) name,
#include "Core/Haptics/GamepadScore.inc"
#undef MU_GAMEPAD_CUE
    Count,
};

enum class HapticSurface { Controller, Handset };

enum class HapticMotorLayout : std::uint8_t
{
    DualMotor,
    SingleMotor,
};

struct HapticDrive
{
    std::uint16_t low  = 0;
    std::uint16_t high = 0;
};

struct HapticPulse
{
    float         lowFrequency  = 0.0f;
    float         highFrequency = 0.0f;
    std::uint32_t durationMs    = 0;
    std::uint32_t delayBeforeMs = 0;
};

struct HapticPattern
{
    HapticCategory           category = HapticCategory::UserInterface;
    int                      priority = 0;
    std::vector<HapticPulse> pulses;
    std::uint32_t repeatMs = 0;
};


struct ControllerPhrase
{
    // Fixed-size, copyable voice. Small semantic cue tags share one
    // controller limiter without allocating a vector for each hit/cast.
    std::array<HapticPulse, 4> pulses{};
    std::uint8_t count = 0;
    int priority = 0;
    std::uint32_t repeatMs = 0;
    std::uint32_t key = 0;
};

struct HapticSettings
{
    bool enabled            = true;
    int  intensityPercent   = 70;
    bool combatEnabled      = true;
    bool uiEnabled          = true;
    bool transactionEnabled = true;
    bool singleMotor        = false;
};

HapticDrive ResolveMotorDrive(float lowFrequency, float highFrequency, int intensityPercent, HapticMotorLayout layout);

class IHapticOutput
{
public:
    virtual ~IHapticOutput()                                                                             = default;
    virtual bool              SupportsRumble() const                                                     = 0;
    virtual HapticMotorLayout GetMotorLayout() const { return HapticMotorLayout::DualMotor; }
    virtual void Play(std::uint16_t lowFrequency, std::uint16_t highFrequency, std::uint32_t durationMs) = 0;
    virtual void Stop()                                                                                  = 0;
};

class HapticScheduler
{
public:
    explicit HapticScheduler(IHapticOutput& output, HapticSurface surface = HapticSurface::Controller);

    void                  SetSettings(const HapticSettings& settings);
    const HapticSettings& GetSettings() const { return m_settings; }
    bool                  Publish(HapticEvent event, double nowMs);
    bool                  PublishCombat(const ControllerPhrase& phrase, double nowMs);
    void                  MarkCombatIntent(double nowMs);
    void                  Update(double nowMs);
    void                  Stop();
    bool                  SupportsRumble() const { return m_output.SupportsRumble(); }

    static const HapticPattern& PatternFor(HapticEvent event);

private:
    bool PublishHandset(HapticEvent event, double nowMs);
    void UpdateHandset(double nowMs);
    bool PublishController(HapticEvent event, double nowMs);
    bool AdmitController(const ControllerPhrase& phrase, double nowMs, bool landmark, bool bypassCategory);
    bool ReadyForController() const;
    bool CanRepeat(const ControllerPhrase& phrase, double nowMs) const;
    HapticMotorLayout EffectiveMotorLayout() const;
    void UpdateController(double nowMs);
    void EndOutput();

    // A single voice, no backlog. Reserve a complete phrase on acceptance;
    // preemption does not refund it, so bursts cannot bypass the duty bound.
    HapticSurface m_surface;
    std::optional<ControllerPhrase> m_voice;
    double m_voiceStart = 0;
    double m_voiceEnd = 0;
    struct EarlyCue { HapticEvent event; double requestedAt; };
    // One brief lookahead slot for low-value clicks and same-frame milestones,
    // never a queue of motor pulses. A real result can replace it without noise.
    std::optional<EarlyCue> m_earlyCue;
    std::optional<double> m_levelRequestAt;
    std::optional<double> m_combatIntentAt;
    std::optional<double> m_budgetTime;
    double m_regularBudget = 310;
    double m_landmarkBudget = 300;

    struct ScheduledPulse
    {
        double startsAtMs    = 0.0;
        double endsAtMs      = 0.0;
        float  lowFrequency  = 0.0f;
        float  highFrequency = 0.0f;
        int    priority      = 0;
    };

    bool                 IsCategoryEnabled(HapticCategory category) const;
    bool                 IsRateLimited(HapticEvent event, double nowMs);
    static std::uint32_t RateLimitMs(HapticEvent event);

    IHapticOutput&                            m_output;
    HapticSettings                            m_settings;
    std::vector<ScheduledPulse>               m_pulses;
    std::unordered_map<std::uint32_t, double> m_lastPublished;
    std::uint16_t                             m_lastLow                = 0;
    std::uint16_t                             m_lastHigh               = 0;
    double                                    m_outputScheduledUntilMs = 0.0;
    bool                                      m_outputActive           = false;
};
}
