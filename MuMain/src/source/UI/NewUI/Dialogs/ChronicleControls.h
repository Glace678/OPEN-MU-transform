#pragma once

#include <array>
#include <string>

namespace UI::Chronicle
{
enum class Action
{
    World, Journal, Company, Models, Back, Close,
    Family, Party, Realm, PreviousSlot, NextSlot, NewWorld, OpenWorld, Classic,
    ThemeField, GenreField, Reshape, ApplyGenre, ActionPreset, DiscoveryPreset, MysteryPreset, SurvivalPreset,
    ActionWeight, DiscoveryWeight, MysteryWeight, SurvivalWeight,
    Up, Down, DialogueField, Witness, Companion, Speak, Scene, Memories, Ties, Commission, Accept,
    Inspect, Listen, Record, Pledge, Keep, Break, Chapter, Status,
    Escort, Hold, AudienceOn, AudienceOff, PerformParty, PerformNearby, Online, Offline, RefreshRoutes, ReloadRoutes,
};

struct Choices
{
    unsigned scope = 0, slot = 0;
    std::array<int,4> weights = {35,85,45,20};
    bool companion = false;
    std::wstring premise, genre, dialogue;
};

// Input gestures and wire construction are separate from widgets; production logic is exercised by the native contract.
bool IsSlider(Action action);
void SetPreset(Choices& state, Action action);
void SetWeight(Choices& state, Action action, int amount);
int ScaleWeight(int pointer, int start, int width);
std::wstring Command(Action action, const Choices& state);
}
