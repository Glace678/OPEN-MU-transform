// Timer.h: interface for the CTimer class.
//////////////////////////////////////////////////////////////////////

#pragma once

#include <chrono>

class CTimer
{
public:
    using Clock = std::chrono::steady_clock;

    CTimer();
    ~CTimer() = default;

    double GetTimeElapsed();  // Time elapsed since the last reset
    double GetAbsTime();      // Absolute time since timer creation
    void   ResetTimer();      // Resets the start time to now

private:
    static_assert(Clock::is_steady, "CTimer must use a monotonic steady clock");
    using TimePoint = std::chrono::time_point<Clock>;

    TimePoint m_startTime;     // Start time for relative measurements
    TimePoint m_absStartTime;  // Absolute start time of the timer
};

class CTimer2
{
public:
    CTimer2() : m_delay(0), m_timeReached(false), m_timerStarted(false) {}
    ~CTimer2() = default;

    void         SetTimer(unsigned int delay);
    unsigned int GetDelay() const;
    void         ResetTimer();
    void         UpdateTime();
    bool         IsTime() const;

private:
    using SteadyClock = std::chrono::steady_clock;
    using TimePoint   = SteadyClock::time_point;

    unsigned int m_delay;
    bool         m_timeReached;
    bool         m_timerStarted;
    TimePoint    m_startTickTime;
};
