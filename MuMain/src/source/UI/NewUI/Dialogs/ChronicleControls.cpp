#include "ChronicleControls.h"

#include <algorithm>
#include <cwctype>

namespace UI::Chronicle
{
namespace
{
std::wstring Clean(std::wstring text, bool hideSeparator=false)
{
    text.erase(std::remove_if(text.begin(),text.end(),[](wchar_t c) { return c < L' ' || c == 127; }),text.end());
    if (hideSeparator) std::replace(text.begin(),text.end(),L'|',L' ');
    const auto first = std::find_if_not(text.begin(),text.end(),[](wchar_t c) { return std::iswspace(c) != 0; });
    const auto last = std::find_if_not(text.rbegin(),text.rend(),[](wchar_t c) { return std::iswspace(c) != 0; }).base();
    return first < last ? std::wstring(first,last) : std::wstring();
}
}

bool IsSlider(Action a) { return a >= Action::ActionWeight && a <= Action::SurvivalWeight; }
void SetWeight(Choices& s, Action a, int amount)
{
    if (IsSlider(a)) s.weights[static_cast<unsigned>(a)-static_cast<unsigned>(Action::ActionWeight)] = (std::clamp)(amount,0,100);
}
int ScaleWeight(int p, int x, int w) { return w <= 0 ? 0 : ((std::clamp)(p-x,0,w)*100+w/2)/w; }

void SetPreset(Choices& s,Action a)
{
    switch (a)
    {
        case Action::ActionPreset: s.weights = {90,35,20,40}; break;
        case Action::DiscoveryPreset: s.weights = {35,85,45,20}; break;
        case Action::MysteryPreset: s.weights = {20,55,95,30}; break;
        case Action::SurvivalPreset: s.weights = {55,40,30,95}; break;
        default: return;
    }
    s.genre.clear();
}

std::wstring Command(Action a,const Choices& s)
{
    using enum Action;
    switch (a)
    {
        case NewWorld: case OpenWorld:
        {
            static constexpr std::array scopes = {L"family",L"party",L"realm"};
            return std::wstring(a == NewWorld ? L"new " : L"start ") + scopes[(std::min)(s.scope,2u)] + L" " + std::to_wstring((std::min)(s.slot,7u));
        }
        case Reshape:
        {
            auto p = Clean(s.premise);
            return p.empty() ? L"" : L"theme " + p;
        }
        case ApplyGenre:
        {
            auto name = Clean(s.genre,true);
            std::wstring r = L"genre " + (name.empty() ? L"" : name + L" | ");
            for (unsigned i=0;i<s.weights.size();++i)
            {
                if (i) r += L',';
                r += std::to_wstring((std::clamp)(s.weights[i],0,100));
            }
            return r;
        }
        case Speak:
        {
            auto line = Clean(s.dialogue);
            return line.empty() ? L"" : (s.companion ? L"companion " : L"talk ") + line;
        }
        case Classic: return L"classic";
        case Scene: return L"scene";
        case Memories: return L"memories";
        case Ties: return L"ties";
        case Commission: return L"commission";
        case Accept: return L"accept";
        case Inspect: return L"inspect";
        case Listen: return L"listen";
        case Record: return L"record";
        case Pledge: return L"pledge";
        case Keep: return L"keep";
        case Break: return L"break";
        case Chapter: return L"chapter";
        case Status: return L"status";
        case Escort: return L"companion escort";
        case Hold: return L"companion hold";
        case AudienceOn: return L"audience on";
        case AudienceOff: return L"audience off";
        case PerformParty: return L"perform party";
        case PerformNearby: return L"perform nearby";
        case Online: return L"online";
        case Offline: return L"offline";
        case RefreshRoutes: return L"models";
        case ReloadRoutes: return L"reload";
        default: return {};
    }
}
}
