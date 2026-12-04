#include "stdafx.h"
#include "ChronicleActions.h"
#include "I18N/All.h"
#include "Data/Translation/MultiLanguage.h"
#include "Dotnet/Connection.h"
#include "Network/Server/ChronicleReader.h"
#include "Network/Server/WSclient.h"
#include "UI/NewUI/NewUISystem.h"

namespace UI::Chronicle
{
bool Send(std::wstring_view command)
{
    if (SocketClient == nullptr || command.empty() || command.size() > Network::Chronicle::MaxRequest) return false;
    // Four bytes per scalar plus terminator: measure/validate UTF-8 before applying the request limit.
    std::vector<char> bytes(command.size() * 4 + 1);
    const std::wstring wide(command);
    CMultiLanguage::ConvertToUtf8(bytes.data(), wide.c_str(), static_cast<int>(bytes.size()));
    std::string payload = "@";
    payload += I18N::GetCurrentLocale();
    payload += ' ';
    payload += bytes.data();
    auto& journal = Network::Chronicle::Journal();
    if (command == L"classic") journal.Reset();
    else if (command.starts_with(L"start ") || command.starts_with(L"new ")) journal.ClearPanel();
    const auto frame = journal.Request(payload);
    if (frame.empty()) return false;
    SocketClient->Send(frame.data(), static_cast<int>(frame.size()));
    return true;
}

bool HandleChat(const wchar_t* text)
{
    if (text == nullptr) return false;
    const std::wstring_view words(text);
    constexpr std::wstring_view Prefix = L"/story";
    if (!words.starts_with(Prefix) || (words.size() > Prefix.size() && words[Prefix.size()] != L' ')) return false;
    if (g_pNewUISystem == nullptr || g_pChatCommandWindow == nullptr) return true;
    g_pNewUISystem->Show(SEASON3B::INTERFACE_COMMAND_LIST);
    const auto args = words.size() > Prefix.size() ? words.substr(Prefix.size() + 1) : std::wstring_view{};
    g_pChatCommandWindow->OpenChronicle(args.empty());
    if (!args.empty()) Send(args);
    return true;
}
}
