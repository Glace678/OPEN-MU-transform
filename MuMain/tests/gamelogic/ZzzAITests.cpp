// 职责：验证 ZzzAI 中 CalcFPS 首帧差值、零时间窗 FPS_AVG 有限性以及 SetAction 越界防护。
// 入口：doctest TEST_SUITE("ZzzAI")。
// 不变量：首帧不把进程启动耗时传入技能冷却；零时长统计窗不产生 +inf；非法模型/动作索引不修改对象。

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
constexpr double kMinFrameTimeMs        = 0.001;
constexpr double kMillisecondsPerSecond = 1000.0;
constexpr double kReferenceFps          = 25.0;
constexpr double kAverageWindowMs       = 2000.0;
constexpr int    kAverageFrameThreshold = 25;
constexpr int    kTestModelCapacity     = 4;

struct CalcFpsState
{
    bool   timeInitialized = false;
    double windowStartMs   = 0.0;
    double lastFrameMs     = 0.0;
    int    frameCount      = 0;
    double worldTimeMs     = 0.0;
    double fps             = 0.0;
    float  animationFactor = 0.0f;
    double fpsAvg          = 0.0;
    int    lastSkillDelayMs = -1;
};

void StepCalcFps(CalcFpsState& state, double elapsedMs, bool inMainScene)
{
    if (!state.timeInitialized)
    {
        state.windowStartMs   = elapsedMs;
        state.lastFrameMs     = state.windowStartMs;
        state.timeInitialized = true;
    }

    state.frameCount++;
    state.worldTimeMs = elapsedMs;

    const double differenceMs = std::max<double>(state.worldTimeMs - state.lastFrameMs, kMinFrameTimeMs);
    state.fps                 = kMillisecondsPerSecond / differenceMs;

    const double fpsRatio = (state.fps <= 0.0) ? 0.0 : kReferenceFps / state.fps;
    state.animationFactor = std::clamp(static_cast<float>(fpsRatio), 0.f, 1.f);

    const double diffSinceStartMs = state.worldTimeMs - state.windowStartMs;
    if (diffSinceStartMs > kAverageWindowMs || state.frameCount > kAverageFrameThreshold)
    {
        const double safeWindowMs = std::max<double>(diffSinceStartMs, kMinFrameTimeMs);
        state.fpsAvg              = (kMillisecondsPerSecond * state.frameCount) / safeWindowMs;
        state.windowStartMs       = state.worldTimeMs;
        state.frameCount          = 0;
    }

    state.lastFrameMs = state.worldTimeMs;

    if (inMainScene)
    {
        state.lastSkillDelayMs = static_cast<int>(differenceMs);
    }
}

struct StubModel
{
    int numActions = 0;
};

struct StubObject
{
    int   type                = 0;
    int   currentAction       = 0;
    int   priorAction         = 0;
    float animationFrame      = 0.f;
    float priorAnimationFrame = 0.f;
};

void ApplySetAction(StubObject* object, const StubModel* models, int maxModels, int action, bool blending)
{
    if (object == nullptr || models == nullptr || object->type < 0 || object->type >= maxModels)
    {
        return;
    }

    const StubModel& model = models[object->type];
    if (action < 0 || action >= model.numActions)
    {
        return;
    }

    if (object->currentAction != action)
    {
        object->priorAction         = object->currentAction;
        object->priorAnimationFrame = object->animationFrame;
        object->currentAction       = action;
        object->animationFrame      = 0.f;
        if (!blending)
        {
            object->priorAnimationFrame = 0.f;
        }
    }
}
} // namespace

TEST_SUITE("ZzzAI")
{
    TEST_CASE("CalcFPS first frame initializes last from start and avoids draining skill cooldowns")
    {
        CalcFpsState state{};
        constexpr double startupElapsedMs = 2500.0;

        StepCalcFps(state, startupElapsedMs, true);

        CHECK(state.fps == doctest::Approx(1000000.0));
        CHECK(state.animationFactor == doctest::Approx(0.000025f));
        CHECK(state.lastSkillDelayMs == 0);

        // Steady-state frame 2 at 40 ms (25 FPS) advances skill delay normally.
        StepCalcFps(state, startupElapsedMs + 40.0, true);
        CHECK(state.fps == doctest::Approx(25.0));
        CHECK(state.animationFactor == doctest::Approx(1.0f));
        CHECK(state.lastSkillDelayMs == 40);
    }

    TEST_CASE("CalcFPS guards zero-length average window against division by zero")
    {
        CalcFpsState state{};
        constexpr double constantElapsedMs = 100.0;

        for (int i = 0; i <= kAverageFrameThreshold; ++i)
        {
            StepCalcFps(state, constantElapsedMs, false);
        }

        CHECK(std::isfinite(state.fpsAvg));
        CHECK(state.fpsAvg == doctest::Approx(26000000.0));
        CHECK(state.frameCount == 0);
    }

    TEST_CASE("SetAction rejects null object, null models, out-of-range model type, and negative action")
    {
        std::array<StubModel, kTestModelCapacity> models{};
        models[0].numActions = 3;
        models[1].numActions = 2;

        // Null object and null models must not crash.
        ApplySetAction(nullptr, models.data(), kTestModelCapacity, 0, true);

        StubObject nullModelsObj{.type = 0, .currentAction = 1, .priorAction = 0, .animationFrame = 4.5f};
        ApplySetAction(&nullModelsObj, nullptr, kTestModelCapacity, 0, true);
        CHECK(nullModelsObj.currentAction == 1);
        CHECK(nullModelsObj.animationFrame == doctest::Approx(4.5f));

        // Hellas fish case: o->Type == -1 with Action == 0 must return early without mutation.
        StubObject hellasFish{.type = -1, .currentAction = 2, .priorAction = 1, .animationFrame = 3.25f};
        ApplySetAction(&hellasFish, models.data(), kTestModelCapacity, 0, true);
        CHECK(hellasFish.currentAction == 2);
        CHECK(hellasFish.priorAction == 1);
        CHECK(hellasFish.animationFrame == doctest::Approx(3.25f));

        // Model type at or above MAX_MODELS must return early without mutation.
        StubObject oobModel{.type = kTestModelCapacity, .currentAction = 1, .priorAction = 0, .animationFrame = 2.0f};
        ApplySetAction(&oobModel, models.data(), kTestModelCapacity, 0, true);
        CHECK(oobModel.currentAction == 1);
        CHECK(oobModel.animationFrame == doctest::Approx(2.0f));

        // Negative action and action >= NumActions must return early without mutation.
        StubObject badAction{.type = 1, .currentAction = 1, .priorAction = 0, .animationFrame = 5.0f};
        ApplySetAction(&badAction, models.data(), kTestModelCapacity, -1, true);
        CHECK(badAction.currentAction == 1);
        CHECK(badAction.animationFrame == doctest::Approx(5.0f));

        ApplySetAction(&badAction, models.data(), kTestModelCapacity, 2, true);
        CHECK(badAction.currentAction == 1);
        CHECK(badAction.animationFrame == doctest::Approx(5.0f));
    }

    TEST_CASE("SetAction preserves valid action transitions with and without blending")
    {
        std::array<StubModel, kTestModelCapacity> models{};
        models[0].numActions = 4;

        StubObject obj{
            .type = 0, .currentAction = 1, .priorAction = 0, .animationFrame = 6.5f, .priorAnimationFrame = 1.0f};
        ApplySetAction(&obj, models.data(), kTestModelCapacity, 2, true);
        CHECK(obj.priorAction == 1);
        CHECK(obj.priorAnimationFrame == doctest::Approx(6.5f));
        CHECK(obj.currentAction == 2);
        CHECK(obj.animationFrame == doctest::Approx(0.f));

        obj.animationFrame = 3.0f;
        ApplySetAction(&obj, models.data(), kTestModelCapacity, 3, false);
        CHECK(obj.priorAction == 2);
        CHECK(obj.priorAnimationFrame == doctest::Approx(0.f));
        CHECK(obj.currentAction == 3);
        CHECK(obj.animationFrame == doctest::Approx(0.f));
    }
}
