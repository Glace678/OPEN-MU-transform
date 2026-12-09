// Scene-level diagnostic command dispatch for the legacy chat and debug console.
#pragma once

#include <string>

namespace Scenes::Diagnostics
{
bool HandleCommand(const std::wstring& command, bool consoleReady);
}
