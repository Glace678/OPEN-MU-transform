// Deterministic, hardware-free playtest of the production haptic scheduler and
// combat feedback. Not a perception test and not a simulation of game balance.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Core/Haptics/CombatFeedback.h"
#include "Network/Server/CombatHapticPolicy.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace Core::Haptics;
using namespace Core::Haptics::Combat;
using namespace std::string_view_literals;

namespace
{
struct Signal { double low = 0, high = 0; };
struct Command
{
    int from = 0;
    int until = 0;
    Signal target;
};

struct Recorder final : IHapticOutput
{
    bool SupportsRumble() const override { return available; }
    void Play(std::uint16_t low, std::uint16_t high, std::uint32_t duration) override
    {
        calls.push_back({time, time + static_cast<int>(duration), {low / 65535.0, high / 65535.0}});
    }
    void Stop() override { calls.push_back({time, time, {}}); }
    int time = 0;
    bool available = true;
    std::vector<Command> calls;
};

struct Tally { int requested = 0, admitted = 0; };

// The same harness also builds against the pre-tuning tree, which did not
// consume the final bit. Keep the trace identical for an honest A/B.
template <typename FeedbackVersion>
HitCue Deliver(FeedbackVersion& state, int target, bool damage, unsigned grade, bool streak,
               std::uint64_t now, bool final)
{
    if constexpr (requires { state.ConfirmedDamage(target, damage, grade, streak, now, final); })
        return state.ConfirmedDamage(target, damage, grade, streak, now, final);
    else
        return state.ConfirmedDamage(target, damage, grade, streak, now);
}

struct Replay
{
    explicit Replay(int strength = 70, bool available = true, bool singleMotor = false) : scheduler(output)
    {
        output.available = available;
        HapticSettings s;
        s.intensityPercent = strength;
        s.singleMotor = singleMotor;
        scheduler.SetSettings(s);
    }

    void Event(HapticEvent event, std::string_view tag)
    {
        auto& stats = tally[std::string(tag)];
        ++stats.requested;
        stats.admitted += scheduler.Publish(event, output.time);
    }

    void Score(const ControllerPhrase& phrase, std::string_view tag)
    {
        auto& stats = tally[std::string(tag)];
        ++stats.requested;
        if (phrase.count)
            stats.admitted += scheduler.PublishCombat(phrase, output.time);
    }

    // Replay the same local request/feedback types as the client integration:
    // play no hit on intent, feed damage only after the production policy.
    template <typename SchedulerVersion>
    void Arm(SchedulerVersion& s)
    {
        if constexpr (requires { s.MarkCombatIntent(output.time); })
            s.MarkCombatIntent(output.time);
    }
    void Basic(int target, AttackStyle style)
    {
        Arm(scheduler);
        feedback.RequestBasic(target, style, output.time);
    }
    void Req(unsigned id, int target, bool area)
    {
        Arm(scheduler);
        feedback.RequestSkill(id, target, area, output.time);
    }
    void Cast(unsigned id, int target, bool local = true, bool accepted = true)
    {
        if (local)
            Score(feedback.ConfirmedCast(id, target, output.time, accepted), "cast");
    }
    void Hit(int target, bool damage = true, unsigned kind = 0, bool multi = false,
             bool localVictim = false, bool personal = true, bool streak = false, bool final = false)
    {
        const auto c = Network::Server::HitFeedback(localVictim, personal, damage, kind, multi);
        if (!c)
            return;
        if (!localVictim)
        {
            const unsigned grade = *c == HapticEvent::HeavyHit ? 2 : *c == HapticEvent::CriticalHit ? 1 : 0;
            const auto result = Deliver(feedback, target, damage, grade, streak, output.time, final);
            if (result.attributed)
            {
                Score(result.phrase, "contact");
                return;
            }
            if (streak)
                return;
        }
        Event(*c, localVictim ? "injury" : "unattributed");
    }

    void At(int when, std::function<void()> f) { actions.emplace_back(when, std::move(f)); }

    void Run(int duration, int fps, int skipBegin = -1, int skipEnd = -1)
    {
        length = duration;
        std::stable_sort(actions.begin(), actions.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::size_t cursor = 0;
        for (int t = 0; t < duration; ++t)
        {
            if (t >= skipBegin && t < skipEnd)
                continue; // thread stalls: callbacks wait, but hardware deadlines do not
            output.time = t;
            while (cursor < actions.size() && actions[cursor].first <= t)
                actions[cursor++].second();
            if (!t || (t + 1) * fps / 1000 != t * fps / 1000 || t == skipEnd)
                scheduler.Update(t);
        }
    }

    Recorder output;
    HapticScheduler scheduler;
    Feedback feedback;
    std::map<std::string, Tally> tally;
    std::vector<std::pair<int, std::function<void()>>> actions;
    int length = 0;
};

enum class Motor { Dual, LowOnly, HighOnly, Folded };
constexpr std::string_view Names[] = {"dual", "low-only", "high-only", "folded"};
struct Response
{
    std::vector<Signal> frames;
    double peak = 0.0;
    int motorOnMs = 0;
    int longestCommandMs = 0;
    int positiveCommands = 0;
    int ghostCommands = 0;
    int provenBeats = 0;
    int effectiveMs = 0;
    int longestEffectiveMs = 0;
    int p95WindowMs = 0;
    int lastCommandMs = 0;
};

Response Model(const Replay& r, Motor mode, double riseScale = 1.0, double threshold = .10)
{
    // First-order motor envelopes: arbitrary, declared stress cases, NOT
    // measured hardware constants. 1ms sampling; "effective" needs at least
    // 12ms without interruption at >=10% of modeled actuator magnitude.
    const auto factor = [](double tau) { return 1.0 - std::exp(-1.0 / tau); };
    const double riseLow = factor((mode == Motor::Folded ? 32 : 26) * riseScale);
    const double riseHigh = factor(12 * riseScale);
    const double fallLow = factor(18), fallHigh = factor(10);
    Response out;
    out.frames.resize(static_cast<std::size_t>(r.length));
    const auto& calls = r.output.calls;
    for (std::size_t i = 0; i < calls.size(); ++i)
    {
        const auto& c = calls[i];
        if (c.until <= c.from || (c.target.low <= 0 && c.target.high <= 0))
            continue;
        ++out.positiveCommands;
        const int next = i + 1 < calls.size() ? calls[i + 1].from : r.length;
        const int played = (std::min)({c.until, next, r.length}) - c.from;
        out.ghostCommands += played < 12;
    }

    std::vector<int> prefix(static_cast<std::size_t>(r.length) + 1);
    int driven = 0, hot = 0;
    const auto recordRun = [&]() {
        if (hot >= 12)
        {
            ++out.provenBeats;
            out.effectiveMs += hot;
            out.longestEffectiveMs = (std::max)(out.longestEffectiveMs, hot);
        }
    };
    std::size_t cursor = 0;
    Command last{};
    Signal state{};
    for (int t = 0; t < r.length; ++t)
    {
        while (cursor < calls.size() && calls[cursor].from <= t)
            last = calls[cursor++];
        Signal target = t < last.until ? last.target : Signal{};
        if (mode == Motor::LowOnly) target.high = 0.0;
        if (mode == Motor::HighOnly) target.low = 0.0;
        if (mode == Motor::Folded) target = {(std::max)(target.low, target.high), 0.0};
        const bool on = target.low > 0 || target.high > 0;
        prefix[t + 1] = prefix[t] + on;
        if (on)
        {
            ++driven;
            ++out.motorOnMs;
            out.lastCommandMs = t + 1;
            out.longestCommandMs = (std::max)(out.longestCommandMs, driven);
        }
        else
            driven = 0;
        state.low += (target.low - state.low) * (target.low > state.low ? riseLow : fallLow);
        state.high += (target.high - state.high) * (target.high > state.high ? riseHigh : fallHigh);
        const double magnitude = (std::max)(state.low, state.high);
        out.peak = (std::max)(out.peak, magnitude);
        if (magnitude >= threshold)
        {
            ++hot;
            out.frames[t] = state;
        }
        else
        {
            recordRun();
            hot = 0;
        }
    }
    recordRun();
    if (r.length >= 5000)
    {
        std::vector<int> loads;
        for (int start = 0; start + 5000 <= r.length; start += 250)
            loads.push_back(prefix[start + 5000] - prefix[start]);
        std::sort(loads.begin(), loads.end());
        out.p95WindowMs = loads[(loads.size() - 1) * 95 / 100];
    }
    return out;
}

struct Row
{
    std::string name;
    int strength;
    int fps;
    int duration;
    Motor mode;
    Response out;
    std::map<std::string, Tally> stats;
};
std::vector<Row> rows;
void Evaluate(std::string_view name, Replay& r, int strength, int fps, int length,
              bool models = false, int stallStart = -1, int stallEnd = -1)
{
    r.Run(length, fps, stallStart, stallEnd);
    for (Motor mode : {Motor::Dual, Motor::LowOnly, Motor::HighOnly, Motor::Folded})
    {
        if (mode != Motor::Dual && !models) break;
        auto s = Model(r, mode);
        std::vector<Signal>().swap(s.frames);
        rows.push_back({std::string(name), strength, fps, length, mode, std::move(s), r.tally});
    }
}

void Opening()
{
    Replay r;
    r.feedback.SetActor(3, CLASS_KNIGHT);
    for (int i = 0; i < 123; ++i)
    {
        const int t = 300 + i * 697, target = 100 + i / 3;
        r.At(t, [&] { r.Event(HapticEvent::InputAcknowledged, "input"); });
        r.At(t + 14, [&, target, i] { r.Basic(target, i % 3 == 0 ? AttackStyle::Greatsword : AttackStyle::SwordRight); });
        r.At(t + 112, [&, target, i] { r.Hit(target, i % 9 != 5, i % 11 == 4 ? 3 : 0); });
        if (i % 4 == 2) r.At(t + 239, [&, i] { r.Hit(3, true, i % 5, false, true); });
        if (i % 3 == 2) r.At(t + 314, [&] { r.Event(HapticEvent::MonsterDefeated, "kill"); });
        if (i % 19 == 7) r.At(t + 499, [&] { r.Event(HapticEvent::ItemConsumed, "potion"); });
    }
    Evaluate("opening-90s", r, 70, 60, 90000, true);
}

void Combo(int strength, int fps, bool longGrind)
{
    Replay r(strength);
    r.feedback.SetActor(4, CLASS_RAGEFIGHTER);
    const int duration = longGrind ? 900000 : 30000;
    const auto times = (duration - 300) / 271;
    for (int i = 0; i < times; ++i)
    {
        const int t = 94 + i * 271, target = 120 + i / 4;
        const unsigned id = i % 4 == 0 ? 264 : i % 4 == 1 ? 261 : i % 4 == 2 ? 260 : 262;
        const bool area = id == 264;
        r.At(t, [&] { r.Event(HapticEvent::InputAcknowledged, "input"); });
        r.At(t + 9, [&, id, target, area] { r.Req(id, area ? -1 : target, area); });
        if (i % 2)
        {
            r.At(t + 91, [&, id, target] { r.Cast(id, target); });
            r.At(t + 107, [&, target, i] { r.Hit(target, true, i % 4, false, false, true, true); });
        }
        else
        {
            r.At(t + 91, [&, target, area] { r.Hit(target, true, 3, false, false, true, !area); });
            r.At(t + 107, [&, id, target, area] { r.Cast(id, area ? -1 : target); });
        }
        for (int u : {114, 139, 161, 184})
            r.At(t + u, [&, target, area, u] { r.Hit(area ? target + 40 : target, true, 0, false, false, true, !area, !area && u == 184); });
        r.At(t + 121, [&, id, target] { r.Cast(id, target, false); }); // observation, not local input
        if (i % 8 == 4) r.At(t + 96, [&] { r.Hit(4, true, 2, false, true); });
        if (i % 13 == 4) r.At(t + 201, [&] { r.Event(HapticEvent::ItemPickedUp, "loot"); });
        if (i % 19 == 10) r.At(t + 254, [&] { r.Event(HapticEvent::MonsterDefeated, "kill"); });
    }
    Evaluate(longGrind ? "grind-15min" : "combo-and-splash-30s", r, strength, fps, duration,
             longGrind || (strength == 40 && fps == 30));
}

void DuelDistance(bool ranged)
{
    Replay r;
    r.feedback.SetActor(2, ranged ? CLASS_HIGHELF : CLASS_BLADEMASTER);
    const int lag = ranged ? 430 : 83;
    for (int i = 0; i < 8; ++i)
    {
        const int t = 110 + i * 840, target = 205 + i / 3;
        const auto style = ranged ? (i % 2 ? AttackStyle::WingCrossbow : AttackStyle::Bow)
                                  : (i % 2 ? AttackStyle::DualRight : AttackStyle::Greatsword);
        r.At(t, [&] { r.Event(HapticEvent::InputAcknowledged, "input"); });
        r.At(t + 9, [&, target, style] { r.Basic(target, style); });
        r.At(t + lag, [&, target, i] { r.Hit(target, i != 5, i % 5 == 2 ? 3 : 0); });
    }
    Evaluate(ranged ? "elf-projectile-flight" : "knight-close-contact", r, 70, 60, 7100, true);
}

void ReleaseOrCancel(bool canceled)
{
    Replay r;
    r.feedback.SetActor(9, CLASS_GRANDMASTER);
    r.At(200, [&] { r.Cast(58, -1); });
    for (int i = 1; i <= 10; ++i)
    {
        r.At(410 + (i - 1) * 500, [&, i] { r.Score(r.feedback.NovaStage(58, i, r.output.time), "charge"); });
    }
    if (canceled)
        r.At(2900, [&] { r.feedback.EndNova(); });
    else
    {
        r.At(2900, [&] { r.Cast(40, 9); });
        for (int i = 0; i < 7; ++i)
            r.At(2920 + i * 10, [&, i] { r.Hit(150 + i); });
    }
    Evaluate(canceled ? "nova-cancel" : "nova-release", r, 70, 60, 6100);
}

void Boss(bool levelFirst, bool withLevel)
{
    Replay r;
    r.feedback.SetActor(6, CLASS_LORDEMPEROR);
    for (int i = 0; i < 129; ++i)
    {
        const int t = 100 + i * 237;
        r.At(t, [&, i] { r.Req(i % 2 ? 62 : 78, -1, true); });
        r.At(t + 87, [&, i] { r.Cast(i % 2 ? 62 : 78, -1); });
        r.At(t + 97, [&] { r.Hit(200); });
        if (i % 3 == 2) r.At(t + 108, [&] { r.Hit(6, true, 3, false, true); });
    }
    const auto boss = [&] {
        if (const auto state = Network::Server::KillFeedback(false, true, true, true))
            r.Event(*state, "boss");
    };
    const auto level = [&] { r.Event(HapticEvent::LevelUp, "level"); };
    if (withLevel && levelFirst) r.At(31000, level);
    r.At(31000, boss);
    if (withLevel && !levelFirst) r.At(31000, level);
    // Measure result separately from preceding fight; duration, tail, and quiet.
    r.At(31002, [&] { r.Event(HapticEvent::ItemPickedUp, "loot_after_boss"); });
    Evaluate(!withLevel ? "boss-only" : levelFirst ? "boss-level-then-kill" : "boss-kill-then-level",
             r, 70, 60, 32100, true);
}

void Menus(int strength)
{
    Replay r(strength);
    for (int i = 0; i < 19; ++i)
    {
        const int t = 365 + i * 1700;
        for (int j = 0; j < 7; ++j)
        {
            r.At(t + j * 56, [&] { r.Event(HapticEvent::InputAcknowledged, "input"); });
            r.At(t + j * 56 + 5, [&] { r.Event(HapticEvent::FocusMoved, "focus"); });
        }
        r.At(t + 432, [&] { r.Event(HapticEvent::Confirmed, "confirm"); });
        r.At(t + 443, [&, i] { r.Event(i % 5 == 2 ? HapticEvent::OperationFailed : HapticEvent::PurchaseSucceeded, "purchase"); });
        r.At(t + 456, [&] { r.Event(HapticEvent::FocusMoved, "focus"); });
        r.At(t + 905, [&] { r.Event(HapticEvent::Cancelled, "cancel"); });
    }
    Evaluate("shopping-and-menus", r, strength, 60, 34000, true);
}

void EarlyLossAndStalls(int fps)
{
    Replay r;
    for (int i = 0; i < 13; ++i)
    {
        const int t = 200 + i * 441;
        r.At(t, [&] { r.Event(HapticEvent::InputAcknowledged, "input"); });
        r.At(t + 5, [&, i] {
            auto p = i % 2 ? SkillPhrase(CLASS_WIZARD, 3, Phase::Cast) : SkillPhrase(CLASS_WIZARD, 4, Phase::Cast);
            r.Score(p, "cast");
        });
        r.At(t + 12, [&, i] {
            if (i % 3 == 0)
                r.Event(HapticEvent::Injured, "injury");
        });
    }
    Evaluate("preempt-and-stall", r, 70, fps, 6600, false, 1100, 1230);
}

void LostDevice(bool available)
{
    Replay r(70, available);
    r.At(70, [&] { r.Event(HapticEvent::BossDefeated, "boss"); });
    r.At(151, [&] { r.scheduler.Stop(); r.feedback.Reset(); r.output.available = false; });
    r.At(228, [&] { r.output.available = available; });
    Evaluate(available ? "unplug-no-replay" : "unsupported", r, 70, 30, 1200);
}

double Difference(const Response& a, const Response& b)
{
    double nearest = 1;
    // Consider +/- 8 ms of onset jitter before calling a pair distinguishable.
    for (int lag : {-8, -4, 0, 4, 8})
    {
        double delta = 0, maxSum = 0;
        for (int t = 0; t < static_cast<int>(a.frames.size()); t += 4)
        {
            const auto x = a.frames[t];
            const auto y = t + lag < 0 || t + lag >= static_cast<int>(b.frames.size()) ? Signal{} : b.frames[t + lag];
            delta += std::abs(x.low - y.low) + std::abs(x.high - y.high);
            maxSum += (std::max)(x.low, y.low) + (std::max)(x.high, y.high);
        }
        if (maxSum > 0)
            nearest = (std::min)(nearest, delta / maxSum);
    }
    return nearest;
}

struct Audibility { int seen = 0, total = 0, similar = 0, compared = 0, attackSeen = 0, attackTotal = 0; };
Audibility Compare(int strength, int fps, Motor mode, double riseScale = 1.0, double threshold = .10, bool verbose = false)
{
    Audibility n;
    const bool singleMotor = (mode == Motor::Folded);
    std::vector<std::tuple<double, unsigned, unsigned, unsigned>> similar;
    for (unsigned cls = CLASS_START; cls <= CLASS_END; ++cls)
    {
        std::vector<std::pair<unsigned, Response>> heard;
        for (const auto& skill : Skills)
        {
            if (!(skill.classMask & (1u << cls))) continue;
            ++n.total;
            Replay r(strength, true, singleMotor);
            r.At(10, [&] { r.Score(SkillPhrase(cls, skill.id, Phase::Cast), "cast"); });
            r.Run(550, fps);
            auto r2 = Model(r, mode, riseScale, threshold);
            if (!r2.provenBeats) continue;
            ++n.seen;
            for (const auto& e : heard)
            {
                const auto diff = Difference(r2, e.second);
                n.similar += diff < .20;
                ++n.compared;
                // Prefer redesigning distinct moves, not separating two ranks of the same skill.
                if (verbose && diff < .22 && FindSkill(e.first)->base != skill.base)
                    similar.emplace_back(diff, cls, e.first, skill.id);
            }
            heard.emplace_back(skill.id, std::move(r2));
        }
        for (unsigned i = 1; i < static_cast<unsigned>(AttackStyle::Count); ++i)
        {
            ++n.attackTotal;
            Replay r(strength, true, singleMotor);
            r.At(10, [&] { r.Score(AttackPhrase(cls, static_cast<AttackStyle>(i), Phase::Contact), "basic"); });
            r.Run(400, fps);
            n.attackSeen += Model(r, mode, riseScale, threshold).provenBeats > 0;
        }
    }
    std::sort(similar.begin(), similar.end());
    for (std::size_t i = 0; i < (std::min)(similar.size(), std::size_t{20}); ++i)
    {
        const auto [d, cls, a, b] = similar[i];
        std::cout << "nearest," << strength << ',' << fps << ',' << Names[static_cast<int>(mode)]
                  << ',' << cls << ',' << a << ',' << b << ',' << d << '\n';
    }
    return n;
}

void Print(const Row& row)
{
    const auto& o = row.out;
    std::cout << "scene," << row.name << ',' << row.strength << ',' << row.fps << ',' << Names[static_cast<int>(row.mode)]
              << ',' << o.motorOnMs * 100.0 / row.duration << ',' << o.p95WindowMs / 50.0
              << ',' << o.longestCommandMs << ',' << o.longestEffectiveMs << ',' << o.ghostCommands << ','
              << o.positiveCommands << ',' << o.provenBeats << ',' << o.effectiveMs << ',' << o.lastCommandMs << ','
              << o.peak * 100 << '\n';
    if (row.mode == Motor::Dual)
        for (const auto& [name, count] : row.stats)
            std::cout << "events," << row.name << ',' << row.strength << ',' << row.fps << ',' << name << ','
                      << count.requested << ',' << count.admitted << '\n';
}
}

int main(int argc, char** argv)
{
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "format: scene,name,intensity,fps,actuator,drive_percent,p95_5s_percent,max_drive_ms,max_proxy_ms,sub12ms_commands,"
                 "positive_commands,proxy_beats,proxy_ms,last_drive_end,proxy_peak_percent\n";
    std::cout << "format: catalog,intensity,fps,actuator,rise_scale,threshold,visible_casts,all_casts,similar_pairs,"
                 "audible_pairs,visible_attacks,all_attacks\n";
    Opening();
    DuelDistance(false);
    DuelDistance(true);
    for (int fps : {15, 30, 60, 144})
    {
        Combo(70, fps, false);
        EarlyLossAndStalls(fps);
    }
    Combo(40, 30, false);
    Combo(70, 60, true);
    ReleaseOrCancel(false);
    ReleaseOrCancel(true);
    Boss(false, false);
    Boss(false, true);
    Boss(true, true);
    Menus(0);
    Menus(40);
    Menus(70);
    LostDevice(true);
    LostDevice(false);
    for (const auto& r : rows) Print(r);
    for (int strength : {25, 40, 70, 100})
        for (Motor device : {Motor::Dual, Motor::LowOnly, Motor::HighOnly, Motor::Folded})
            for (int fps : {30, 60})
            {
                const auto n = Compare(strength, fps, device, 1, .10, strength == 70 && fps == 60 && device == Motor::Dual);
                std::cout << "catalog," << strength << ',' << fps << ',' << Names[static_cast<int>(device)] << ",1,.10,"
                          << n.seen << ',' << n.total << ',' << n.similar << ',' << n.compared << ','
                          << n.attackSeen << ',' << n.attackTotal << '\n';
            }
    // A much slower folded motor and higher proxy threshold, intentionally
    // difficult. Factors are only sensitivity probes; no device claims.
    const auto tough = Compare(40, 30, Motor::Folded, 1.4, .13);
    std::cout << "catalog,40,30,folded,1.4,.13," << tough.seen << ',' << tough.total << ',' << tough.similar << ','
              << tough.compared << ',' << tough.attackSeen << ',' << tough.attackTotal << '\n';
    if (argc == 2 && argv[1] == "--verify"sv)
    {
        const auto at = [](std::string_view name, int strength = 70, int fps = 60, Motor mode = Motor::Dual) -> const Row& {
            const auto it = std::find_if(rows.begin(), rows.end(), [&](const Row& row) {
                return row.name == name && row.strength == strength && row.fps == fps && row.mode == mode;
            });
            if (it == rows.end()) std::abort();
            return *it;
        };
        const auto& grind = at("grind-15min");
        const auto& a = at("boss-kill-then-level").out;
        const auto& b = at("boss-level-then-kill").out;
        const auto& shops = at("shopping-and-menus").out;
        const auto coverage = Compare(70, 60, Motor::Dual);
        const auto single = Compare(70, 60, Motor::LowOnly);
        const auto folded40 = Compare(40, 30, Motor::Folded);
        bool valid = true;
        const auto guard = [&](bool ok, const char* invariant) {
            if (!ok)
                std::cerr << "playtest check: " << invariant << '\n';
            valid &= ok;
        };
        guard(grind.out.motorOnMs * 100.0 / grind.duration < 18.5, "15-minute duty is bounded below 18.5%");
        guard(grind.out.p95WindowMs <= 975, "95th percentile of five-second duty stays at or below 19.5%");
        guard(grind.out.longestCommandMs <= 125, "normal grind cannot become one continuous hardware command");
        guard(grind.stats.at("contact").admitted > 150, "real current combo contact survives stale old tickets");
        guard(grind.stats.at("injury").admitted >= 320, "pressure does not hide most hurt warnings");
        guard(shops.ghostCommands <= 2, "same-frame confirmation and transaction should not emit ghost taps");
        guard(a.lastCommandMs == b.lastCommandMs && a.lastCommandMs >= at("boss-only").out.lastCommandMs + 50,
              "Boss with same-frame level has its own longer silent-separated tail in either order");
        guard(at("nova-cancel").out.lastCommandMs < 2900 && at("nova-release").out.lastCommandMs > 2900,
              "cancel stops new charge beats and emits no release");
        guard(at("unplug-no-replay", 70, 30).out.lastCommandMs == 151, "the old Boss tail does not replay on reconnect");
        guard(at("unsupported", 70, 30).out.positiveCommands == 0 &&
              at("shopping-and-menus", 0).out.positiveCommands == 0, "off / absent hardware are quiet");
        guard(at("elf-projectile-flight").stats.at("contact").admitted >= 7 &&
              at("knight-close-contact").stats.at("contact").admitted >= 7,
              "ranged flight delay and short melee still receive their own contact");
        guard(coverage.seen * 100 >= coverage.total * 99 && single.seen * 100 >= single.total * 90,
              "most scores cross the 70% replay proxy without assuming two functioning actuators");
        guard(folded40.seen == folded40.total && folded40.attackSeen == folded40.attackTotal,
              "40% single-motor folding keeps every cast and basic attack above spin-up threshold");
        return valid ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
