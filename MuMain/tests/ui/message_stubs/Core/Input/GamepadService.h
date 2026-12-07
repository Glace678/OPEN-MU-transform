// Purpose: provide recorded controller edges to real modal-manager tests.
#pragma once
namespace Core::Input
{
class GamepadService
{
public:
    struct State
    {
        struct
        {
            bool leftPressed{}, leftReleased{};
        } pointer;
    } state;
    bool connected{};
    bool IsConnected() const { return connected; }
    static GamepadService& Instance()
    {
        static GamepadService service;
        return service;
    }
    const State& LastFrameState() const { return state; }
};
}
