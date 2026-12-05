// Purpose: compare original and refactored inventory rules using the game's actual C++ data types.
// Entry: run compare_inventory.py with a Linux MuMain compilation database.
// Inputs: the runner extracts both sets of functions from their respective source trees.
// Scope: item ordering, help columns, event tickets and guild/castle mark colors; no GUI startup.
// Invariant: compare cached output cells and packed palette words, not just displayed strings.
#include "stdafx.h"
#include "Engine/Object/ZzzInventory.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <random>

namespace Fixture
{
struct AttributeFixture
{
    unsigned Level, Strength, AddStrength, Dexterity, AddDexterity;
    unsigned Energy, AddEnergy, Vitality, AddVitality, Charisma, AddCharisma;
} heroStats;
auto* CharacterAttribute = &heroStats;

struct HeroFixture { int Class; } hero;
auto* Hero = &hero;
struct ClassFixture
{
    int GetBaseClass(int value) { return value; }
    int IsSecondClass(int value) { return value % 2; }
} gCharacterManager;
struct TempleWindow
{
    bool CheckEnterLevel(int& level)
    {
        level = 3;
        return true;
    }
} temple;
auto* g_pCursedTempleEnterWindow = &temple;

ITEM_ATTRIBUTE ItemAttribute[MAX_ITEM]{};
int ItemHelp{};
constexpr int iMaxLevel = 15;
int g_iCurrentItem = -1;
int g_iItemInfo[16][17];
unsigned MarkColor[16];

#include "InventoryShared.inc"
namespace Before
{
#include "InventoryBefore.inc"
}
namespace After
{
#include "InventoryAfter.inc"
}

bool CompareSortOrder(std::mt19937& random)
{
    constexpr WORD options[] = {AT_IMPROVE_DAMAGE, AT_IMPROVE_MAGIC, AT_IMPROVE_CURSE,
                                AT_IMPROVE_BLOCKING, AT_IMPROVE_DEFENSE, AT_LUCK};
    for (int index = 0; index < 200000; ++index)
    {
        ITEM left{}, right{};
        left.Type = random() % MAX_ITEM;
        right.Type = index % 19 ? left.Type : random() % MAX_ITEM;
        left.Class = random() % 7;
        right.Class = index % 37 ? left.Class : random() % 7;
        left.Level = random() % 16;
        right.Level = index % 5 ? left.Level : random() % 16;
        left.HasSkill = random() % 2;
        right.HasSkill = index % 6 ? left.HasSkill : random() % 2;
        left.ExcellentFlags = random() % 64;
        right.ExcellentFlags = index % 7 ? left.ExcellentFlags : random() % 64;
        left.SpecialNum = random() % std::size(left.Special);
        right.SpecialNum = index % 13 ? left.SpecialNum : random() % std::size(right.Special);
        for (std::size_t j = 0; j < std::size(left.Special); ++j)
        {
            left.Special[j] = options[random() % std::size(options)];
            right.Special[j] = index % 3 ? left.Special[j] : options[random() % std::size(options)];
            left.SpecialValue[j] = random() % 100;
            right.SpecialValue[j] = index % 2 ? left.SpecialValue[j] : random() % 100;
        }
        left.Durability = random() % 256;
        right.Durability = random() % 256;
        if (Before::CompareItem(left, right) != After::CompareItem(left, right))
        {
            std::printf("ordering mismatch at sample %d\n", index);
            return false;
        }
    }
    return true;
}

void SetAttributeFixture(int item, std::mt19937& random)
{
    auto& row = ItemAttribute[item];
    row.Level = random() % 160;
    row.DamageMin = random() % 250;
    row.DamageMax = random() % 250;
    row.Defense = random() % 250;
    row.SuccessfulBlocking = random() % 250;
    row.MagicPower = random() % 250;
    row.RequireStrength = item % 6 ? random() % 200 : 0;
    row.RequireDexterity = item % 5 ? random() % 200 : 0;
    row.RequireVitality = item % 4 ? random() % 200 : 0;
    row.RequireCharisma = item % 3 ? random() % 200 : 0;
    row.RequireEnergy = item % 2 ? random() % 200 : 0;
    row.RequireLevel = item % 5 ? random() % 400 : 0;
}

bool CompareHelpColumns(std::mt19937& random)
{
    heroStats = {800, 200, 400, 100, 300, 400, 200, 300, 100, 400, 200};
    for (ItemHelp = 0; ItemHelp < MAX_ITEM; ++ItemHelp)
    {
        SetAttributeFixture(ItemHelp, random);
        int expected[16][17]{};
        std::memset(g_iItemInfo, ItemHelp & 0xff, sizeof(g_iItemInfo));
        g_iCurrentItem = -1;
        Before::ComputeItemInfo(ItemHelp);
        std::memcpy(expected, g_iItemInfo, sizeof(expected));
        std::memset(g_iItemInfo, ItemHelp & 0xff, sizeof(g_iItemInfo));
        g_iCurrentItem = -1;
        After::ComputeItemInfo(ItemHelp);
        if (std::memcmp(expected, g_iItemInfo, sizeof(expected)) != 0)
        {
            std::printf("help-column mismatch for item %d\n", ItemHelp);
            return false;
        }
    }
    return true;
}

bool CompareTickets()
{
    constexpr int events[] = {FREETICKET_TYPE_DEVILSQUARE, FREETICKET_TYPE_BLOODCASTLE,
                              FREETICKET_TYPE_CURSEDTEMPLE, FREETICKED_TYPE_CHAOSCASTLE, -9};
    for (unsigned level = 0; level <= 65535; ++level)
    {
        heroStats.Level = level;
        for (int family : {0, int(CLASS_DARK)})
        {
            hero.Class = family;
            for (const int event : events)
                if (Before::CaculateFreeTicketLevel(event) != After::CaculateFreeTicketLevel(event))
                    return false;
        }
    }
    return true;
}

bool CompareMarkColors()
{
    for (unsigned alpha = 0; alpha < 256; ++alpha)
    {
        unsigned expected[16]{};
        Before::BuildMark(alpha);
        std::memcpy(expected, MarkColor, sizeof(expected));
        After::BuildOrganizationMarkPalette(alpha);
        if (std::memcmp(expected, MarkColor, sizeof(expected)) != 0)
            return false;
    }
    return true;
}
} // namespace Fixture

int main()
{
    std::mt19937 random(248173);
    if (!Fixture::CompareSortOrder(random) || !Fixture::CompareHelpColumns(random) ||
        !Fixture::CompareTickets() || !Fixture::CompareMarkColors())
        return 1;
    std::printf("200000 item pairs; %d help cells; 655360 tickets; 4096 palette words: exact.\n", MAX_ITEM * 16 * 17);
}
