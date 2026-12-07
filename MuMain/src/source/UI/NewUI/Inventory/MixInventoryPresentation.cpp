// Mix inventory frame and recipe presentation.
// Keep the existing localized labels, coordinates and mix-specific colors.
// Separate recipe state and socket input from the presentation functions.
// The mix controller delegates all displayed values to the existing recipe manager.

#include "stdafx.h"
#include "UI/NewUI/Inventory/NewUIMixInventory.h"
#include "UI/NewUI/NewUISystem.h"
#include "UI/NewUI/Dialogs/NewUICustomMessageBox.h"
#include "GameLogic/Items/MixMgr.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzCharacter.h"
#include "I18N/All.h"

#include "Audio/DSPlaySound.h"
#include "Network/Server/SocketSystem.h"

using namespace SEASON3B;

void CNewUIMixInventory::RenderFrame()
{
    RenderImage(IMAGE_MIXINVENTORY_BACK, m_Pos.x, m_Pos.y, 190.f, 429.f);
    RenderImage(IMAGE_MIXINVENTORY_TOP, m_Pos.x, m_Pos.y, 190.f, 64.f);
    RenderImage(IMAGE_MIXINVENTORY_LEFT, m_Pos.x, m_Pos.y + 64, 21.f, 320.f);
    RenderImage(IMAGE_MIXINVENTORY_RIGHT, m_Pos.x + INVENTORY_WIDTH - 21, m_Pos.y + 64, 21.f, 320.f);
    RenderImage(IMAGE_MIXINVENTORY_BOTTOM, m_Pos.x, m_Pos.y + INVENTORY_HEIGHT - 45, 190.f, 45.f);

    wchar_t szText[256] = {
        0,
    };
    float fPos_x = m_Pos.x + 15.0f, fPos_y = m_Pos.y;
    float fLine_y = 13.0f;

    g_pRenderText->SetFont(g_hFontBold);
    g_pRenderText->SetTextColor(220, 220, 220, 255);
    g_pRenderText->SetBgColor(0, 0, 0, 0);
    RenderMixHeading(szText, fPos_x, fPos_y, fLine_y);
    if (GetMixState() == MIX_FINISHED)
        return;

    RenderMixRecipeName(szText, fPos_x, fPos_y, fLine_y);
    RenderMixSuccessRate(szText, fPos_x, fPos_y, fLine_y);
    RenderMixCost(szText, fPos_x, fPos_y, fLine_y);
    RenderMixRecipeDetails(szText, fPos_x, fPos_y);
    RenderMixDescriptions(fPos_x, fPos_y);
    RenderMixButton();
}

void CNewUIMixInventory::RenderMixHeading(wchar_t (&szText)[256], float fPos_x, float fPos_y, float& fLine_y)
{
    RenderMixTitle(szText, fPos_x, fPos_y, fLine_y);
    fLine_y += 12;
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
        case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
        case SEASON3A::MIXTYPE_GOBLIN_ADD380:
        case SEASON3A::MIXTYPE_TRAINER:
            swprintf_s(szText, _countof(szText), I18N::Game::TaxRateDChangedInRealTime, g_nChaosTaxRate);
            g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y, szText, 160.0f, 0, RT3_SORT_CENTER);
            break;
        default:
            fLine_y -= 5;
            break;
    }
}

void CNewUIMixInventory::RenderMixTitle(wchar_t (&szText)[256], float fPos_x, float fPos_y, float& fLine_y)
{
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
            mu_swprintf(szText, L"%ls", I18N::Game::RegularCombination);
            break;
        case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
            mu_swprintf(szText, L"%ls", I18N::Game::ChaosWeaponCombination);
            break;
        case SEASON3A::MIXTYPE_GOBLIN_ADD380:
            mu_swprintf(szText, L"%ls", I18N::Game::ItemOptionCombination);
            break;
        case SEASON3A::MIXTYPE_CASTLE_SENIOR:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::Store1640);
            break;
        case SEASON3A::MIXTYPE_TRAINER:
            mu_swprintf(szText, L"%ls", I18N::Game::ResurrectSpirit);
            break;
        case SEASON3A::MIXTYPE_OSBOURNE:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::Refine);
            break;
        case SEASON3A::MIXTYPE_JERRIDON:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::Restore);
            break;
        case SEASON3A::MIXTYPE_ELPIS:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::Refine);
            break;
        case SEASON3A::MIXTYPE_CHAOS_CARD:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::ChaosCardCombination);
            break;
        case SEASON3A::MIXTYPE_CHERRYBLOSSOM:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::SpiritOfCherryBlossoms);
            break;
        case SEASON3A::MIXTYPE_EXTRACT_SEED:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::Extraction);
            break;
        case SEASON3A::MIXTYPE_SEED_SPHERE:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::Assembly);
            break;
        case SEASON3A::MIXTYPE_ATTACH_SOCKET:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::Application);
            break;
        case SEASON3A::MIXTYPE_DETACH_SOCKET:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::Destruction);
            break;
        default:
            fLine_y += 5.0f;
            mu_swprintf(szText, L"%ls", I18N::Game::Chaos);
            break;
    }
    g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y, szText, 160.0f, 0, RT3_SORT_CENTER);
}

void CNewUIMixInventory::RenderMixRecipeName(wchar_t (&szText)[256], float fPos_x, float fPos_y, float& fLine_y)
{
    fLine_y += 24;
    if (!g_MixRecipeMgr.IsReadyToMix())
        g_pRenderText->SetTextColor(255, 48, 48, 255);
    else
        g_pRenderText->SetTextColor(255, 255, 48, 255);
    g_pRenderText->SetBgColor(40, 40, 40, 128);

    g_MixRecipeMgr.GetCurRecipeName(szText, 1);
    g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y, szText);
    fLine_y += 10;
    if (g_MixRecipeMgr.GetCurRecipeName(szText, 2))
        g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y, szText);
    fLine_y += 10;
}

void CNewUIMixInventory::RenderMixSuccessRate(wchar_t (&szText)[256], float fPos_x, float fPos_y, float& fLine_y)
{
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
        case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
        case SEASON3A::MIXTYPE_GOBLIN_ADD380:
        case SEASON3A::MIXTYPE_OSBOURNE:
        case SEASON3A::MIXTYPE_ELPIS:
        case SEASON3A::MIXTYPE_TRAINER:
        case SEASON3A::MIXTYPE_EXTRACT_SEED:
        case SEASON3A::MIXTYPE_SEED_SPHERE:
            if (g_MixRecipeMgr.IsReadyToMix() && g_MixRecipeMgr.GetPlusChaosRate() > 0 &&
                g_MixRecipeMgr.GetCurRecipe()->m_bMixOption == 'F')
            {
                g_pRenderText->SetTextColor(255, 255, 48, 255);
                g_pRenderText->SetBgColor(40, 40, 40, 128);
                wchar_t szBaseText[256] = {};
                swprintf_s(szBaseText, _countof(szBaseText), I18N::Game::SSuccessRateD, I18N::Game::Combining,
                           g_MixRecipeMgr.GetSuccessRate());
                swprintf_s(szText, _countof(szText), L"%ls + %d%%", szBaseText, g_MixRecipeMgr.GetPlusChaosRate());
                g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y, szText);
                g_pRenderText->SetTextColor(210, 230, 255, 255);
            }
            else
            {
                g_pRenderText->SetTextColor(210, 230, 255, 255);
                g_pRenderText->SetBgColor(40, 40, 40, 128);
                switch (g_MixRecipeMgr.GetMixInventoryType())
                {
                    case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
                    case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
                    case SEASON3A::MIXTYPE_GOBLIN_ADD380:
                    case SEASON3A::MIXTYPE_EXTRACT_SEED:
                    case SEASON3A::MIXTYPE_SEED_SPHERE:
                        swprintf_s(szText, _countof(szText), I18N::Game::SSuccessRateD, I18N::Game::Combining,
                                   g_MixRecipeMgr.GetSuccessRate());
                        break;
                    case SEASON3A::MIXTYPE_TRAINER:
                        swprintf_s(szText, _countof(szText), I18N::Game::SSuccessRateD, I18N::Game::Resurrection,
                                   g_MixRecipeMgr.GetSuccessRate());
                        break;
                    case SEASON3A::MIXTYPE_OSBOURNE:
                        swprintf_s(szText, _countof(szText), I18N::Game::SSuccessRateD, I18N::Game::Refine,
                                   g_MixRecipeMgr.GetSuccessRate());
                        break;
                    case SEASON3A::MIXTYPE_ELPIS:
                        swprintf_s(szText, _countof(szText), I18N::Game::SSuccessRateD, I18N::Game::Refine,
                                   g_MixRecipeMgr.GetSuccessRate());
                        break;
                }
                g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y, szText);
            }
            fLine_y += 20;
            break;
    }
}

void CNewUIMixInventory::RenderMixCost(wchar_t (&szText)[256], float fPos_x, float fPos_y, float& fLine_y)
{
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
        case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
        case SEASON3A::MIXTYPE_GOBLIN_ADD380:
        case SEASON3A::MIXTYPE_CASTLE_SENIOR:
        case SEASON3A::MIXTYPE_TRAINER:
        case SEASON3A::MIXTYPE_JERRIDON:
        case SEASON3A::MIXTYPE_EXTRACT_SEED:
        case SEASON3A::MIXTYPE_SEED_SPHERE:
        case SEASON3A::MIXTYPE_ATTACH_SOCKET:
        case SEASON3A::MIXTYPE_DETACH_SOCKET: {
            wchar_t szGoldText[32];
            wchar_t szGoldText2[32];

            ConvertGold(g_MixRecipeMgr.GetReqiredZen(), szGoldText);
            ConvertChaosTaxGold(g_MixRecipeMgr.GetReqiredZen(), szGoldText2);
            if (g_MixRecipeMgr.IsReadyToMix() && g_MixRecipeMgr.GetCurRecipe()->m_bRequiredZenType == 'C')
            {
                swprintf_s(szText, _countof(szText), I18N::Game::RequiredZenForPotionSS, szGoldText2, szGoldText);
            }
            else
            {
                swprintf_s(szText, _countof(szText), I18N::Game::RequiredZenSS, szGoldText2, szGoldText);
            }

            g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y, szText);
        }
            fLine_y += 20;
            break;
    }
}

void CNewUIMixInventory::RenderMixRecipeDetails(wchar_t (&szText)[256], float fPos_x, float fPos_y)
{
    constexpr float fLine_y = 203;

    int iTextPos_y = 0;
    if (g_MixRecipeMgr.GetMostSimilarRecipe() != NULL)
    {
        g_pRenderText->SetTextColor(220, 220, 220, 255);
        g_pRenderText->SetBgColor(40, 40, 40, 128);

        wchar_t szTempText[2][100] = {0};
        int     iTextLines         = 0;
        if (!g_MixRecipeMgr.IsReadyToMix() && g_MixRecipeMgr.GetMostSimilarRecipeName(szTempText[0], 1) == TRUE)
        {
            swprintf_s(szText, _countof(szText), I18N::Game::AssemblyPredictionS, szTempText[0]);
            iTextLines = CutStr(szText, szTempText[0], 150, 2, 100);

            for (int i = 0; i < iTextLines; i++)
            {
                if (i >= 2)
                    break;

                g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y + (iTextPos_y * 15), szTempText[i]);
                iTextPos_y++;
            }
        }
        int iResult;
        for (int iLine = 0; iLine < 8; ++iLine)
        {
            iResult = g_MixRecipeMgr.GetSourceName(iLine, szText);
            if (iResult == SEASON3A::MIX_SOURCE_ERROR)
                break;
            else if (iResult == SEASON3A::MIX_SOURCE_NO)
                g_pRenderText->SetTextColor(255, 50, 20, 255);
            else if (iResult == SEASON3A::MIX_SOURCE_PARTIALLY)
                g_pRenderText->SetTextColor(210, 230, 255, 255);
            else if (iResult == SEASON3A::MIX_SOURCE_YES)
                g_pRenderText->SetTextColor(255, 255, 48, 255);

            iTextLines = CutStr(szText, szTempText[0], 156, 2, 100);

            for (int i = 0; i < iTextLines; i++)
            {
                if (i >= 2)
                    break;

                g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y + (iTextPos_y * 15), szTempText[i]);
                iTextPos_y++;
            }
        }
    }
    else if (g_MixRecipeMgr.IsMixInit())
    {
        g_pRenderText->SetTextColor(255, 50, 20, 255);
        g_pRenderText->SetBgColor(40, 40, 40, 128);

        swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::PleaseUploadTheAssemblyItems);
        g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y, szText);
        iTextPos_y++;
    }
    else
    {
        g_pRenderText->SetTextColor(255, 50, 20, 255);
        g_pRenderText->SetBgColor(40, 40, 40, 128);

        swprintf_s(szText, _countof(szText), I18N::Game::AssemblyPredictionS, L" ");
        g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y, szText);

        swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::ImproperItemsForCombination);
        g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y + (++iTextPos_y) * 15, szText);
    }

    RenderMixRecipeAdvice(szText, fPos_x, fPos_y, fLine_y, iTextPos_y + 1);
}

void CNewUIMixInventory::RenderMixRecipeAdvice(wchar_t (&szText)[256], float fPos_x, float fPos_y,
                                               float fLine_y, int iTextPos_y)
{
    g_pRenderText->SetTextColor(255, 50, 20, 255);
    g_pRenderText->SetBgColor(40, 40, 40, 128);

    if (g_MixRecipeMgr.IsReadyToMix())
    {
        if (g_MixRecipeMgr.GetCurRecipeDesc(szText, 1) == TRUE)
            g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y + (++iTextPos_y) * 15, szText);
        if (g_MixRecipeMgr.GetCurRecipeDesc(szText, 2) == TRUE)
            g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y + (++iTextPos_y) * 15, szText);
        if (g_MixRecipeMgr.GetCurRecipeDesc(szText, 3) == TRUE)
            g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y + (++iTextPos_y) * 15, szText);
    }
    else if (g_MixRecipeMgr.GetMostSimilarRecipe() != NULL)
    {
        if (g_MixRecipeMgr.GetRecipeAdvice(szText, 1) == TRUE)
            g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y + (++iTextPos_y) * 15, szText);
        if (g_MixRecipeMgr.GetRecipeAdvice(szText, 2) == TRUE)
            g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y + (++iTextPos_y) * 15, szText);
        if (g_MixRecipeMgr.GetRecipeAdvice(szText, 3) == TRUE)
            g_pRenderText->RenderText(fPos_x, fPos_y + fLine_y + (++iTextPos_y) * 15, szText);
    }
}

void CNewUIMixInventory::RenderMixButton()
{
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_TRAINER:
            m_BtnMix.ChangeToolTipText(&I18N::Game::Resurrection, true);
            break;
        case SEASON3A::MIXTYPE_OSBOURNE:
            m_BtnMix.ChangeToolTipText(&I18N::Game::Refine, true);
            break;
        case SEASON3A::MIXTYPE_JERRIDON:
            m_BtnMix.ChangeToolTipText(&I18N::Game::Restore, true);
            break;
        case SEASON3A::MIXTYPE_ELPIS:
            m_BtnMix.ChangeToolTipText(&I18N::Game::Refine, true);
            break;
        case SEASON3A::MIXTYPE_EXTRACT_SEED:
            m_BtnMix.ChangeToolTipText(&I18N::Game::Extraction, true);
            break;
        case SEASON3A::MIXTYPE_SEED_SPHERE:
            m_BtnMix.ChangeToolTipText(&I18N::Game::Assembly, true);
            break;
        case SEASON3A::MIXTYPE_ATTACH_SOCKET:
            m_BtnMix.ChangeToolTipText(&I18N::Game::Application, true);
            break;
        case SEASON3A::MIXTYPE_DETACH_SOCKET:
            m_BtnMix.ChangeToolTipText(&I18N::Game::Destruction, true);
            break;
        default:
            m_BtnMix.ChangeToolTipText(&I18N::Game::Combining, true);
            break;
    }
    m_BtnMix.Render();
}

void CNewUIMixInventory::RenderMixDescriptions(float fPos_x, float fPos_y)
{
    wchar_t szText[256] = {};
    if (!RenderMixCraftDescription(szText, fPos_x, fPos_y))
        RenderMixEventDescription(szText, fPos_x, fPos_y);
}

bool CNewUIMixInventory::RenderMixCraftDescription(wchar_t (&szText)[256], float fPos_x, float fPos_y)
{
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
        case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
        case SEASON3A::MIXTYPE_GOBLIN_ADD380:
            return true;
        case SEASON3A::MIXTYPE_CASTLE_SENIOR: {
            g_pRenderText->SetBgColor(0, 0, 0, 0);
            g_pRenderText->SetTextColor(200, 200, 200, 255);
            for (int i = 0; i < 6; ++i)
                g_pRenderText->RenderText(fPos_x, fPos_y + 270 + i * 13, I18N::Game::Lookup(1644 + i), 160.0f, 0,
                                          RT3_SORT_CENTER);
        }
        return true;
        case SEASON3A::MIXTYPE_TRAINER:
            return true;
        case SEASON3A::MIXTYPE_OSBOURNE: {
            g_pRenderText->SetBgColor(0, 0, 0, 0);
            g_pRenderText->SetTextColor(255, 255, 255, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::RefineTheItemToCreate);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 0 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::TheRefiningStone);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 1 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), I18N::Game::SForOnlyS, I18N::Game::Refine,
                       I18N::Game::WeaponsOrShields);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 2 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::Allowed);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 3 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            g_pRenderText->SetTextColor(255, 0, 0, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::ItemWillDisappearWhenFailed);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 4 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
        }
        return true;
        case SEASON3A::MIXTYPE_JERRIDON: {
            g_pRenderText->SetBgColor(0, 0, 0, 0);
            g_pRenderText->SetTextColor(255, 255, 255, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::RestorationIsDeletingThe);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 0 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::ReinforcementOption);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 1 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::OfTheWeapons);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 2 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::ForRestoringReinforcedItem);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 3 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::ReinforcementOptionHasToBe);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 4 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::DeletedThroughRestoration);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 5 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
        }
        return true;
        case SEASON3A::MIXTYPE_ELPIS:
            g_pRenderText->SetBgColor(0, 0, 0, 0);
            g_pRenderText->SetTextColor(255, 255, 255, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::GettingThroughRefiningProcess);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 0 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::OfJewelOfHarmonyOrignal);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 1 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::GemstoneWillGiveMorePower);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 2 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            return true;
        default:
            return false;
    }
}

void CNewUIMixInventory::RenderMixEventDescription(wchar_t (&szText)[256], float fPos_x, float fPos_y)
{
    switch (g_MixRecipeMgr.GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_CHAOS_CARD: {
            g_pRenderText->SetBgColor(0, 0, 0, 0);

            g_pRenderText->SetTextColor(255, 40, 20, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::Warning2223);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 4 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);

            g_pRenderText->SetTextColor(255, 255, 255, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::CombinationsCanBeUsedOnceAtATime);
            g_pRenderText->RenderText(fPos_x - 10, fPos_y + 250 + 6 * 13, szText, 200.0f, 0, RT3_SORT_LEFT);

            g_pRenderText->SetTextColor(255, 255, 255, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::MoreThan2X4SpaceInInventoryIsNeeded);
            g_pRenderText->RenderText(fPos_x - 10, fPos_y + 250 + 7 * 13, szText, 200.0f, 0, RT3_SORT_LEFT);

            g_pRenderText->SetTextColor(255, 255, 255, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::YouCanAchieveSpecialItemsWithCombinations);
            g_pRenderText->RenderText(fPos_x - 10, fPos_y + 250 + 8 * 13, szText, 200.0f, 0, RT3_SORT_LEFT);
        }
        break;
        case SEASON3A::MIXTYPE_CHERRYBLOSSOM: {
            g_pRenderText->SetBgColor(0, 0, 0, 0);

            g_pRenderText->SetTextColor(255, 40, 20, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::Warning2223);
            g_pRenderText->RenderText(fPos_x, fPos_y + 250 + 0 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);

            g_pRenderText->SetTextColor(255, 255, 255, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::_255GoldenCherryBlossomBranches);
            g_pRenderText->RenderText(fPos_x - 10, fPos_y + 250 + 2 * 13, szText, 160.0f, 0, RT3_SORT_LEFT);

            g_pRenderText->SetTextColor(255, 255, 255, 255);
            swprintf_s(szText, _countof(szText), L"%ls",
                       I18N::Game::OnlyTheSameTypeOfCherryBlossomsBranchesCanBeUploaded);
            g_pRenderText->RenderText(fPos_x - 10, fPos_y + 250 + 3 * 13, szText, 180.0f, 0, RT3_SORT_LEFT);

            g_pRenderText->SetTextColor(255, 255, 255, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::MoreThan2X4SpaceInInventoryIsNeeded);
            g_pRenderText->RenderText(fPos_x - 10, fPos_y + 250 + 4 * 13, szText, 200.0f, 0, RT3_SORT_LEFT);
        }
        break;
        case SEASON3A::MIXTYPE_ATTACH_SOCKET:
            g_pRenderText->SetBgColor(0, 0, 0, 0);
            g_pRenderText->SetTextColor(200, 200, 200, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::SelectApplicableSocket);
            g_pRenderText->RenderText(fPos_x, fPos_y + 280 + 0 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            m_SocketListBox.Render();
            break;
        case SEASON3A::MIXTYPE_DETACH_SOCKET:
            g_pRenderText->SetBgColor(0, 0, 0, 0);
            g_pRenderText->SetTextColor(200, 200, 200, 255);
            swprintf_s(szText, _countof(szText), L"%ls", I18N::Game::SelectDestructibleSocket);
            g_pRenderText->RenderText(fPos_x, fPos_y + 280 + 0 * 13, szText, 160.0f, 0, RT3_SORT_CENTER);
            m_SocketListBox.Render();
            break;
        default:
            break;
    }
}
