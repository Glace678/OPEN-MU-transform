// Purpose: Kalima admission rules and map item tooltips.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kalima map hooks, creature models and water state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Core/Time/FrameScaling.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Render/Terrain/CSWaterTerrain.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Skills/SkillManager.h"
#include "Camera/CameraProjection.h"
#include "I18N/All.h"

extern int     WaterTextureNumber;
extern wchar_t TextList[50][100];
extern int     TextListColor[50];
extern int     TextBold[50];
#define NUM_HELLAS 7

static const int g_iKalimaLevel[14][2] = {{40, 999},  {131, 999}, {181, 999}, {231, 999}, {281, 999},
                                          {331, 999}, {350, 999}, {20, 999},  {111, 999}, {161, 999},
                                          {211, 999}, {261, 999}, {311, 999}, {350, 999}};
BYTE GetHellasLevel(CLASS_TYPE Class, int Level)
{
    int startIndex = 0;
    int baseClass  = gCharacterManager.GetBaseClass(Class);
    if (baseClass == CLASS_DARK || baseClass == CLASS_DARK_LORD || baseClass == CLASS_RAGEFIGHTER)
    {
        startIndex = NUM_HELLAS;
    }

    int byLevel = 0;
    for (int i = 0; i < NUM_HELLAS; i++)
    {
        byLevel++;
        if (Level >= g_iKalimaLevel[startIndex + i][0] && Level <= g_iKalimaLevel[startIndex + i][1])
        {
            break;
        }
    }
    return byLevel;
}

bool EnableKalima(CLASS_TYPE Class, int Level, int ItemLevel)
{
    if (ItemLevel < 1 || ItemLevel > NUM_HELLAS)
    {
        return false;
    }

    int startIndex = 0;

    auto baseClass = gCharacterManager.GetBaseClass(Class);
    if (baseClass == CLASS_DARK || baseClass == CLASS_DARK_LORD || baseClass == CLASS_RAGEFIGHTER)
    {
        startIndex = NUM_HELLAS;
    }

    if (Level < g_iKalimaLevel[startIndex + ItemLevel - 1][0])
    {
        return false;
    }

    return true;
}

bool GetUseLostMap(bool bDrawAlert)
{
    int Level = CharacterAttribute->Level;

    int startIndex = 0;

    int baseClass = gCharacterManager.GetBaseClass(Hero->Class);
    if (baseClass == CLASS_DARK || baseClass == CLASS_DARK_LORD || baseClass == CLASS_RAGEFIGHTER)
    {
        startIndex = NUM_HELLAS;
    }

    if (bDrawAlert && Hero->SafeZone)
    {
        g_pSystemLogBox->AddText(I18N::Game::CanTBeUsedInTheSafeZone, SEASON3B::TYPE_ERROR_MESSAGE);
        return false;
    }

    if (Level >= g_iKalimaLevel[startIndex][0])
    {
        return true;
    }

    if (bDrawAlert)
    {
        wchar_t Text[100];
        mu_swprintf(Text, I18N::Game::OnlyAboveLevelDCanUse, g_iKalimaLevel[startIndex][0]);
        g_pSystemLogBox->AddText(Text, SEASON3B::TYPE_ERROR_MESSAGE);
    }

    return false;
}

int RenderHellasItemInfo(ITEM* ip, int textNum)
{
    int TextNum = textNum;
    switch (ip->Type)
    {
        case ITEM_LOST_MAP: {
            int startIndex = 0;
            int baseClass  = gCharacterManager.GetBaseClass(Hero->Class);
            if (baseClass == CLASS_DARK || baseClass == CLASS_DARK_LORD || baseClass == CLASS_RAGEFIGHTER)
            {
                startIndex = NUM_HELLAS;
            }

            int HeroLevel = CharacterAttribute->Level;
            int ItemLevel = ip->Level;

            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            mu_swprintf(TextList[TextNum], L"%ls%ls\t%ls", I18N::Game::Kalima, I18N::Game::Level,
                        I18N::Game::MinLevel);
            TextListColor[TextNum] = TEXT_COLOR_WHITE;
            TextBold[TextNum]      = false;
            TextNum++;
            for (int i = 0; i < NUM_HELLAS; i++)
            {
                mu_swprintf(TextList[TextNum], L"%d\t%d ~ %d", i + 1,
                            g_iKalimaLevel[startIndex + i][0], std::min<int>(400, g_iKalimaLevel[startIndex + i][1]));

                if (ItemLevel == i + 1)
                {
                    TextListColor[TextNum] = TEXT_COLOR_DARKYELLOW;
                }
                else
                {
                    TextListColor[TextNum] = TEXT_COLOR_WHITE;
                }
                TextBold[TextNum] = false;
                TextNum++;
            }

            mu_swprintf(TextList[TextNum], L"\n");
            TextNum++;
            mu_swprintf(TextList[TextNum], I18N::Game::MagicStoneWillAppearWhenYouThrowItInTheScreen);
            TextListColor[TextNum] = TEXT_COLOR_DARKBLUE;
            TextNum++;

            if (HeroLevel < g_iKalimaLevel[startIndex][0])
            {
                mu_swprintf(TextList[TextNum], L"\n");
                TextNum++;
                mu_swprintf(TextList[TextNum], I18N::Game::OnlyAboveLevelDCanUse, g_iKalimaLevel[startIndex][0]);
                TextListColor[TextNum] = TEXT_COLOR_DARKRED;
                TextNum++;
            }
        }
        break;

        case ITEM_SYMBOL_OF_KUNDUN: {
            mu_swprintf(TextList[TextNum], I18N::Game::DD, ip->Durability, 5);
            TextNum++;
            if (ip->Durability >= 5)
            {
                mu_swprintf(TextList[TextNum], I18N::Game::CanCreateLostMap);
                TextListColor[TextNum] = TEXT_COLOR_YELLOW;
                TextNum++;
            }
            else
            {
                mu_swprintf(TextList[TextNum], I18N::Game::DIsLackingToCreateLostMap, (5 - ip->Durability));
                TextListColor[TextNum] = TEXT_COLOR_YELLOW;
                TextNum++;
            }
        }
        break;
    }

    return TextNum;
}
