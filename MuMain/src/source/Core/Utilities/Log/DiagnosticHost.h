// Core dispatches optional diagnostics without owning render, editor, or scene state.
// Installed on the application thread before logging the first graphics capabilities.
#pragma once

#include <string>

class CErrorReport;
namespace Core::Diagnostics
{
struct Host
{
    void (*graphics)(CErrorReport&){};
    bool (*command)(const std::wstring&, bool){};
    bool (*toggleShortcut)(){};
    void (*editorLine)(const char*){};
};

inline Host& CurrentHost()
{
    static Host host{};
    return host;
}
}
