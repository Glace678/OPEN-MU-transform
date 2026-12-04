#pragma once
#include <string_view>

namespace UI::Chronicle
{
bool HandleChat(const wchar_t* text);
void Send(std::wstring_view command);
}
