#include "stdafx.h"
#include "GameLogic/Items/MixMgr.h"
#include "GameLogic/Items/MixSourceCriteria.h"
#include "Data/GameConfig/GameConfig.h"
#include "I18N/All.h"

#include "UI/Legacy/UIManager.h"
#include "Engine/Object/ZzzInventory.h"
#include "GameLogic/Items/CSItemOption.h"
#include "UI/Legacy/UIJewelHarmony.h"
#include "Network/Server/SocketSystem.h"
#include "GameLogic/Skills/SkillManager.h"

#include <algorithm>
#include <cstring>
#include <iterator>

using namespace SEASON3A;

CMixRecipeMgr g_MixRecipeMgr;

void CMixRecipeMgr::LoadRecipes()
{
    OpenRecipeFile(L"Data\\Local\\Mix.bmd");
}

void CMixRecipeMgr::OpenRecipeFile(const wchar_t* szFileName)
{
    int i, j;
    for (j = 0; j < MAX_MIX_TYPES; ++j)
    {
        m_MixRecipe[j].Reset();
    }

    FILE* fp = _wfopen(szFileName, L"rb");
    if (fp == NULL)
    {
        wchar_t Text[256];
        mu_swprintf(Text, L"%ls - File not exist.", szFileName);
        g_ErrorReport.Write(Text);
        MessageBox(g_hWnd, Text, NULL, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
        exit(0);
    }

    int iNumMixRecipes[MAX_MIX_TYPES]{};
    int iSize = sizeof(int) * MAX_MIX_TYPES;
    if (fread(iNumMixRecipes, iSize, 1, fp) != 1)
    {
        fclose(fp);
        return;
    }
    BuxConvert((BYTE*)iNumMixRecipes, iSize);

    iSize = sizeof(MIX_RECIPE);
    for (j = 0; j < MAX_MIX_TYPES; ++j)
    {
        if (feof(fp) || iNumMixRecipes[j] < 0 || iNumMixRecipes[j] > 1000)
        {
            wchar_t Text[256];
            mu_swprintf(Text, L"%ls - Version not matched.", szFileName);
            g_ErrorReport.Write(Text);
            MessageBox(g_hWnd, Text, NULL, MB_OK);
            SendMessage(g_hWnd, WM_DESTROY, 0, 0);
            fclose(fp);
            exit(0);
        }
        for (i = 0; i < iNumMixRecipes[j]; ++i)
        {
            auto* pMixRecipe = new MIX_RECIPE{};
            if (fread(pMixRecipe, iSize, 1, fp) != 1)
            {
                delete pMixRecipe;
                fclose(fp);
                return;
            }
            BuxConvert((BYTE*)pMixRecipe, iSize);
            pMixRecipe->m_iNumMixSoruces = std::clamp<int>(pMixRecipe->m_iNumMixSoruces, 0, MAX_MIX_SOURCES);
            pMixRecipe->m_iNumRateData   = std::clamp<int>(pMixRecipe->m_iNumRateData, 0, MAX_MIX_RATE_TOKEN);
            m_MixRecipe[j].AddRecipe(pMixRecipe);
        }
    }
    fclose(fp);
}

int CMixRecipeMgr::GetMixInventoryType()
{
    assert(m_iMixType >= MIXTYPE_GOBLIN_NORMAL && m_iMixType < MAX_MIX_TYPES && "Undefined combination");
    if (m_iMixType < MIXTYPE_GOBLIN_NORMAL || m_iMixType >= MAX_MIX_TYPES)
    {
        return MIXTYPE_GOBLIN_NORMAL;
    }
    return m_iMixType;
}

STORAGE_TYPE CMixRecipeMgr::GetMixInventoryEquipmentIndex()
{
    switch (GetMixInventoryType())
    {
        case SEASON3A::MIXTYPE_GOBLIN_NORMAL:
        case SEASON3A::MIXTYPE_GOBLIN_CHAOSITEM:
        case SEASON3A::MIXTYPE_GOBLIN_ADD380:
            return STORAGE_TYPE::CHAOS_MIX;
        case SEASON3A::MIXTYPE_CASTLE_SENIOR:
            return STORAGE_TYPE::CHAOS_MIX;
        case SEASON3A::MIXTYPE_TRAINER:
            return STORAGE_TYPE::TRAINER_MIX;
        case SEASON3A::MIXTYPE_OSBOURNE:
            return STORAGE_TYPE::OSBOURNE_MIX;
        case SEASON3A::MIXTYPE_JERRIDON:
            return STORAGE_TYPE::JERRIDON_MIX;
        case SEASON3A::MIXTYPE_ELPIS:
            return STORAGE_TYPE::ELPIS_MIX;
        case SEASON3A::MIXTYPE_CHAOS_CARD:
            return STORAGE_TYPE::CHAOS_CARD_MIX;
        case SEASON3A::MIXTYPE_CHERRYBLOSSOM:
            return STORAGE_TYPE::CHERRYBLOSSOM_MIX;
        case SEASON3A::MIXTYPE_EXTRACT_SEED:
            return STORAGE_TYPE::EXTRACT_SEED_MIX;
        case SEASON3A::MIXTYPE_SEED_SPHERE:
            return STORAGE_TYPE::SEED_SPHERE_MIX;
        case SEASON3A::MIXTYPE_ATTACH_SOCKET:
            return STORAGE_TYPE::ATTACH_SOCKET_MIX;
        case SEASON3A::MIXTYPE_DETACH_SOCKET:
            return STORAGE_TYPE::DETACH_SOCKET_MIX;
        default:
            assert(!"Mix error");
            return STORAGE_TYPE::CHAOS_MIX;
    }
}

void CMixRecipeMgr::ResetMixItemInventory()
{
    m_MixItemInventory.Reset();
}

void CMixRecipeMgr::AddItemToMixItemInventory(ITEM* pItem)
{
    m_MixItemInventory.AddItem(pItem);
}

void CMixRecipeMgr::CheckMixInventory()
{
    if (m_MixItemInventory.GetNumMixItems() == 0)
        m_bIsMixInit = TRUE;
    else
        m_bIsMixInit = FALSE;

    CheckRecipe(m_MixItemInventory.GetNumMixItems(), m_MixItemInventory.GetMixItems());
    CheckRecipeSimilarity(m_MixItemInventory.GetNumMixItems(), m_MixItemInventory.GetMixItems());
}

int CMixRecipeMgr::GetSeedSphereID(int iOrder)
{
    int       iCurrOrder = 0;
    CMixItem* pItems     = m_MixItemInventory.GetMixItems();
    for (int i = 0; i < m_MixItemInventory.GetNumMixItems(); ++i)
    {
        if (pItems[i].m_bySeedSphereID != SOCKET_EMPTY)
        {
            if (iCurrOrder == iOrder)
            {
                return pItems[i].m_bySeedSphereID;
            }
            else
            {
                ++iCurrOrder;
            }
        }
    }
    return SOCKET_EMPTY;
}
