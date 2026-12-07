// Purpose: place controls of each helper page in the same coordinate space as the widgets.
// Entry points: Extension, Tab and Close supply geometry for drawing, hits and navigation.
// Collaborators: the helper extension, radio group, input fields and focus registry.
// Invariant: only controls painted by the active page are offered for activation.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>

namespace UI::HelperLayout
{
struct Rect
{
    int x{}, y{}, width{}, height{};
    Rect Offset(int dx, int dy) const { return {x + dx, y + dy, width, height}; }
};
template <class T>
void PlaceCheck(T& widget, Rect r) { widget.CheckBoxInfo(r.x, r.y, r.width, r.height); }
template <class T>
void PlaceButton(T& widget, Rect r) { widget.ChangeButtonInfo(r.x, r.y, r.width, r.height); }
template <class Navigator>
bool Publish(Navigator& nav, const void* owner, unsigned id, Rect r, bool slider = false)
{
    return nav.Register(owner, id, r.x, r.y, r.width, r.height, true, slider);
}
// Restrict rendering, input and focus to the exact same class/tab page.
template <class Entries, class Visitor>
int VisitVisible(Entries& entries, int tab, int job, Visitor visit)
{
    for (auto& [id, entry] : entries)
    {
        if (job < 0 || static_cast<unsigned>(job) >= std::size(entry.class_character))
            continue;
        if (!entry.class_character[job] || (entry.iNumTab != -1 && entry.iNumTab != tab))
            continue;
        if (visit(id, entry))
            return id;
    }
    return -1;
}

struct Control
{
    unsigned id{};
    Rect bounds{};
};
enum Page
{
    Skill2 = 2, Skill3, ElfPotion, SummonerPotion, Potion, Party, ElfParty
};
enum Action : unsigned
{
    HuntRange = 1, Attacking, Two, Three, Four, Five, PartyHeal, PartyDuration,
    Save = 20, Reset, Exit, PotionBar = 30, HealBar, PartyHealBar, BuffTime
};
constexpr int TabWidth = 56, TabGap = 1;
inline Rect Tab(int index, int x, int y) { return {x + 10 + index * (TabWidth + TabGap), y + 48, TabWidth, 22}; }
inline Rect Close(int x, int y) { return {x + 169, y + 7, 13, 12}; }

struct Extension
{
    std::array<Control, 10> controls{};
    unsigned count{};

    Rect Find(unsigned id) const
    {
        for (unsigned i = 0; i < count; ++i)
            if (controls[i].id == id)
                return controls[i].bounds;
        return {};
    }

    static Extension Place(int page, int x, int y)
    {
        Extension panel;
        const auto add = [&](Action id, Rect rect) { panel.controls[panel.count++] = {id, rect.Offset(x, y)}; };
        if (page == Skill2 || page == Skill3)
        {
            add(HuntRange, {17, 78, 15, 15});
            add(Attacking, {17, 93, 15, 15});
            add(Two, {17, 143, 15, 15});
            add(Three, {17, 158, 15, 15});
            add(Four, {95, 143, 15, 15});
            add(Five, {95, 158, 15, 15});
        }
        if (page == Potion || page == ElfPotion || page == SummonerPotion)
            add(PotionBar, {32, 80, 124, 16});
        if (page == ElfPotion || page == SummonerPotion)
            add(HealBar, {32, 145, 124, 16});
        if (page == ElfParty)
        {
            add(PartyHeal, {17, 78, 15, 15});
            add(PartyHealBar, {32, 100, 124, 16});
        }
        if (page == Party || page == ElfParty)
        {
            const int row = page == ElfParty ? 168 : 78;
            add(PartyDuration, {17, row, 15, 15});
            add(BuffTime, {125, row + 15, 20, 15});
        }
        add(Save, {120, 388, 52, 26});
        add(Reset, {65, 388, 52, 26});
        add(Exit, {20, 388, 36, 29});
        return panel;
    }
};
} // namespace UI::HelperLayout
