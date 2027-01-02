#pragma once

void CapturePendingScreenshot(int width, int height);

// SceneManager.h - Top-level scene orchestration

#include "Core/Platform/WinCompat.h"
#include "Core/Time/FrameClock.h"
#include <cmath>
#include <cstdint>

//=============================================================================
// Frame Timing State
//=============================================================================

class FrameTimingState : public Core::Time::FrameClock
{
public:
    double lastWaterChange        = 0.0;
    bool   waterChangeInitialized = false;

    void AdvanceWaterAnimation(int& waterTextureNumber, double referenceFps)
    {
        constexpr int    NumberOfWaterTextures = 32;
        constexpr double MaxExactSteps         = 9007199254740992.0;  // 2^53: exact double integer ceiling
        const double     nowMs                 = GetCurrentTime();
        if (!std::isfinite(nowMs) || !std::isfinite(referenceFps) || referenceFps <= 0.0)
        {
            return;
        }

        if (!waterChangeInitialized || nowMs < lastWaterChange)
        {
            lastWaterChange        = nowMs;
            waterChangeInitialized = true;
            return;
        }

        const double timePerFrameMs = 1000.0 / referenceFps;
        const double elapsedMs      = nowMs - lastWaterChange;
        if (!std::isfinite(elapsedMs))
        {
            lastWaterChange = nowMs;
            return;
        }
        if (elapsedMs <= timePerFrameMs)
        {
            return;
        }

        // Match legacy strict `elapsed > timePerFrame` step count in O(1).
        const double rawSteps = std::ceil(elapsedMs / timePerFrameMs) - 1.0;
        if (rawSteps <= 0.0)
        {
            return;
        }

        const int normalizedTexture =
            ((waterTextureNumber % NumberOfWaterTextures) + NumberOfWaterTextures) % NumberOfWaterTextures;
        if (rawSteps >= MaxExactSteps)
        {
            const int textureAdvance =
                static_cast<int>(std::fmod(rawSteps, static_cast<double>(NumberOfWaterTextures)));
            waterTextureNumber = (normalizedTexture + textureAdvance) % NumberOfWaterTextures;
            lastWaterChange    = nowMs;
            return;
        }

        const auto steps          = static_cast<std::uint64_t>(rawSteps);
        const int  textureAdvance = static_cast<int>(steps % static_cast<std::uint64_t>(NumberOfWaterTextures));
        waterTextureNumber        = (normalizedTexture + textureAdvance) % NumberOfWaterTextures;
        lastWaterChange += static_cast<double>(steps) * timePerFrameMs;
    }
};

// Global frame timing state
extern FrameTimingState g_frameTiming;

//=============================================================================
// Scene orchestration
//=============================================================================

void UpdateSceneState();
void RenderScene(HDC Hdc);
void MainScene(HDC hDC);

// FPS management (legacy - use g_frameTiming instead)
void   SetTargetFps(double targetFps);
double GetTargetFps();

// Debug overlay controls
void SetShowDebugInfo(bool enabled);
void SetShowFpsCounter(bool enabled);
void ResetFrameStats();

struct FrameStatisticsSnapshot
{
    double actualFps        = 0.0;
    double averageFps       = 0.0;
    double onePercentLowFps = 0.0;
    double slowestFrameFps  = 0.0;
    int    sampleCount      = 0;
};

FrameStatisticsSnapshot GetFrameStatistics();

// GLP-01: GL call/draw/buffer counters + GPU pass timers overlay, console-toggled via
// `$glstats on/off` (muConsoleDebug.cpp). Independent of $details/$fpscounter -- can be
// shown alongside either.
void SetShowGLStats(bool enabled);
