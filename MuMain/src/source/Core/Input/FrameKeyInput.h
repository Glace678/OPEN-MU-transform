// Legacy frame transitions come from the active input host. No host means no events.
// The UI registers its existing key-state queries before the game loop, on the main thread.
#pragma once

namespace Core::Input
{
struct FrameKeys
{
    bool (*press)(int){};
    bool (*release)(int){};
    bool (*none)(int){};
    bool (*repeat)(int){};
    double (*clockMs)(){};
};

inline FrameKeys& FrameKeySource()
{
    static FrameKeys source{};
    return source;
}

inline bool KeyMatches(bool (*query)(int), int key)
{
    return query && query(key);
}

struct MouseButtonEdges
{
    bool& down;
    bool& held;
    bool& up;
    bool& twice;
    bool& previous;
    double& lastTimeMs;
};

inline void AdvanceMouseButton(int key, MouseButtonEdges button, double doubleClickMs)
{
    const auto& source = FrameKeySource();
    if (KeyMatches(source.press, key))
    {
        const double nowMs = source.clockMs ? source.clockMs() : 0.0;
        button.twice = button.previous && nowMs - button.lastTimeMs <= doubleClickMs;
        button.previous = !button.twice;
        button.down = button.held = true;
        button.up = false;
        button.lastTimeMs = nowMs;
        return;
    }
    if ((KeyMatches(source.release, key) || KeyMatches(source.none, key)) && button.held)
    {
        button.down = button.held = button.twice = false;
        button.up = true;
    }
}
}
