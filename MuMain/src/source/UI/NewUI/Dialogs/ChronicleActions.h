#pragma once
#include <string_view>

namespace UI::Chronicle
{
bool HandleChat(const wchar_t* text);
bool Send(std::wstring_view command);
}
