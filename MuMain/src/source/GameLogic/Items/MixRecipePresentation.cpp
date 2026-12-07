// Purpose: Describe recipe ingredients and missing items.
// Entry points: Recipe naming and source descriptions.
// Collaborators: CMixRecipes and the authored mix inventory rules.
// Invariant: Keep original arithmetic, bit flags, and presentation order.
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

BOOL CMixRecipes::GetCurRecipeName(std::span<wchar_t> pszNameOut, int iNameLine)
{
    if (pszNameOut.empty())
        return FALSE;

    if (!IsReadyToMix())
    {
        if (iNameLine == 1)
        {
            switch (g_MixRecipeMgr.GetMixInventoryType())
            {
                case MIXTYPE_TRAINER:
                    mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(),
                        I18N::Game::ItemInappropriateForS, I18N::Game::Resurrection);
                    break;
                case MIXTYPE_OSBOURNE:
                    mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(),
                        I18N::Game::ItemInappropriateForS, I18N::Game::Refine);
                    break;
                case MIXTYPE_JERRIDON:
                    mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(),
                        I18N::Game::ItemInappropriateForS, I18N::Game::Restore);
                    break;
                case MIXTYPE_ELPIS:
                    mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(),
                        I18N::Game::ItemInappropriateForS, I18N::Game::Refine);
                    break;
                default:
                    mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(), L"%ls",
                        I18N::Game::ImproperItemsForCombination);
                    break;
            }
            return TRUE;
        }
        else
            return FALSE;
    }
    return GetRecipeName(GetCurRecipe(), pszNameOut, iNameLine, FALSE);
}

BOOL CMixRecipes::GetRecipeName(MIX_RECIPE* pRecipe, std::span<wchar_t> pszNameOut, int iNameLine, BOOL bSimilarRecipe)
{
    if (pRecipe == NULL || pszNameOut.empty())
        return FALSE;
    if (iNameLine > 2 || iNameLine < 1)
        return FALSE;
    if (pRecipe->m_bMixOption == 'C')
    {
        std::vector<std::wstring> optionTextlist;
        if (g_pItemAddOptioninfo != nullptr)
        {
            g_pItemAddOptioninfo->GetItemAddOtioninfoText(optionTextlist, m_iFirstItemType);
        }
        if (optionTextlist.empty() || bSimilarRecipe)
        {
            if (iNameLine == 1)
            {
                mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(), L"%ls", I18N::Game::Add380ItemOption);
                return TRUE;
            }
            return FALSE;
        }
        if (iNameLine == 1 && optionTextlist.size() >= 1)
        {
            mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(), L"%ls", optionTextlist[0].c_str());
            return TRUE;
        }
        else if (iNameLine == 2 && optionTextlist.size() >= 2)
        {
            mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(), L"%ls", optionTextlist[1].c_str());
            return TRUE;
        }
        return FALSE;
    }
    else
    {
        if (iNameLine == 1)
        {
            if (pRecipe->m_iMixName[1] == 0)
                mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(), L"%ls",
                    I18N::Game::Lookup(pRecipe->m_iMixName[0]));
            else if (pRecipe->m_iMixName[2] == 0)
                mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(), L"%ls %ls",
                    I18N::Game::Lookup(pRecipe->m_iMixName[0]),
                            I18N::Game::Lookup(pRecipe->m_iMixName[1]));
            else
                mu_swprintf_trunc(pszNameOut.data(), pszNameOut.size(), L"%ls %ls %ls",
                    I18N::Game::Lookup(pRecipe->m_iMixName[0]),
                            I18N::Game::Lookup(pRecipe->m_iMixName[1]), I18N::Game::Lookup(pRecipe->m_iMixName[2]));
            return TRUE;
        }
        return FALSE;
    }
}

BOOL CMixRecipes::GetCurRecipeDesc(std::span<wchar_t> pszDescOut, int iDescLine)
{
    if (pszDescOut.empty() || iDescLine > 3 || iDescLine < 1)
        return FALSE;
    if (GetCurRecipe() == NULL)
        return FALSE;
    if (GetCurRecipe()->m_iMixDesc[iDescLine - 1] > 0)
        mu_swprintf_trunc(pszDescOut.data(), pszDescOut.size(), L"%ls",
            I18N::Game::Lookup(GetCurRecipe()->m_iMixDesc[iDescLine - 1]));
    else
        return FALSE;
    return TRUE;
}

BOOL CMixRecipes::GetMostSimilarRecipeName(std::span<wchar_t> pszNameOut, int iNameLine)
{
    return GetRecipeName(GetMostSimilarRecipe(), pszNameOut, iNameLine, TRUE);
}

BOOL CMixRecipes::GetRecipeAdvice(std::span<wchar_t> pszAdviceOut, int iAdivceLine)
{
    if (GetMostSimilarRecipe() == NULL)
        return FALSE;
    if (pszAdviceOut.empty() || iAdivceLine > 3 || iAdivceLine < 1)
        return FALSE;

    if (GetMostSimilarRecipe()->m_iMixAdvice[iAdivceLine - 1] > 0)
        mu_swprintf_trunc(pszAdviceOut.data(), pszAdviceOut.size(), L"%ls",
            I18N::Game::Lookup(GetMostSimilarRecipe()->m_iMixAdvice[iAdivceLine - 1]));
    else
        return FALSE;
    return TRUE;
}

namespace
{
using MixSourceLabel = wchar_t[100];

template <class... Args>
void AppendSourceLabel(MixSourceLabel& label, const wchar_t* format, Args... args)
{
    MixSourceLabel expanded{};
    mu_swprintf_s(expanded, std::size(expanded), format, label, args...);
    std::memcpy(label, expanded, sizeof(expanded));
}

bool IsSpecificMixSource(const MIX_RECIPE_ITEM& item)
{
    const bool levelUnrestricted = item.m_iLevelMin == 0 && item.m_iLevelMax == 255;
    const bool optionUnrestricted = item.m_iOptionMin == 0 && item.m_iOptionMax == 255;
    return item.m_sTypeMin == item.m_sTypeMax && (item.m_iLevelMin == item.m_iLevelMax || levelUnrestricted)
        && (item.m_iOptionMin == item.m_iOptionMax || optionUnrestricted);
}

void SetMixSourceCategory(MixSourceLabel& name, const MIX_RECIPE_ITEM& item)
{
    if (item.m_dwSpecialItem & RCP_SP_ADD380ITEM)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::_380LevelItem);
    else if (item.m_sTypeMin == 0 && item.m_sTypeMax == ITEM_BOOTS + MAX_ITEM_INDEX - 1)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::EquipmentItem);
    else if (item.m_sTypeMin == 0 && item.m_sTypeMax == ITEM_HELPER + MAX_ITEM_INDEX - 1)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::EquipmentItem);
    else if (item.m_sTypeMin == 0 && item.m_sTypeMax == ITEM_STAFF + MAX_ITEM_INDEX - 1)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::WeaponItem);
    else if (item.m_sTypeMin == ITEM_SHIELD &&
             item.m_sTypeMax == ITEM_BOOTS + MAX_ITEM_INDEX - 1)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::DefenseItem);
    else if (item.m_sTypeMin == ITEM_WING && item.m_sTypeMax == ITEM_WINGS_OF_SATAN)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::BasicWing);
    else if (item.m_sTypeMin == ITEM_WINGS_OF_SPIRITS &&
             item.m_sTypeMax == ITEM_WINGS_OF_DARKNESS)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::_2ndWing);
    else if (item.m_sTypeMin == ITEM_WING_OF_CURSE && item.m_sTypeMax == ITEM_WING_OF_CURSE)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::BasicWing);
    else if (item.m_sTypeMin == ITEM_WINGS_OF_DESPAIR &&
             item.m_sTypeMax == ITEM_WINGS_OF_DESPAIR)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::_2ndWing);
    else if (item.m_sTypeMin == item.m_sTypeMax &&
             (item.m_sTypeMin == ITEM_CHAOS_DRAGON_AXE ||
              item.m_sTypeMin == ITEM_CHAOS_NATURE_BOW ||
              item.m_sTypeMin == ITEM_CHAOS_LIGHTNING_STAFF))
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::ChaosWeapon);
    else if (item.m_sTypeMin == ITEM_SEED_FIRE && item.m_sTypeMax == ITEM_SEED_EARTH)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::Seed);
    else if (item.m_sTypeMin == ITEM_SPHERE_MONO && item.m_sTypeMax == ITEM_SPHERE_5)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::Sphere);
    else if (item.m_sTypeMin == ITEM_SEED_SPHERE_FIRE_1 &&
             item.m_sTypeMax == ITEM_SEED_SPHERE_EARTH_5)
        mu_swprintf_s(name, std::size(name), L"%ls", I18N::Game::SeedSphere);
    else if (item.m_sTypeMin == ITEM_SEED_SPHERE_FIRE_1 &&
             item.m_sTypeMax == ITEM_SEED_SPHERE_LIGHTNING_5)
        mu_swprintf_s(name, std::size(name), L"%ls (%ls)", I18N::Game::SeedSphere,
                      I18N::Game::FireIceLightning);
    else if (item.m_sTypeMin == ITEM_SEED_SPHERE_WATER_1 &&
             item.m_sTypeMax == ITEM_SEED_SPHERE_EARTH_5)
        mu_swprintf_s(name, std::size(name), L"%ls (%ls)", I18N::Game::SeedSphere,
                      I18N::Game::WaterWindEarth);
    else
    {
        int iNameLen = wcslen(name);
        for (int j = 1; j <= 3 && iNameLen - j - 1 >= 0; ++j)
            if (name[iNameLen - j] == '+')
                name[iNameLen - j - 1] = '\0';
    }
}

void AddMixLevelDescription(MixSourceLabel& name, const MIX_RECIPE_ITEM& item)
{
    if (item.m_iLevelMin == 0 && item.m_iLevelMax == 255)
        ;
    else if (item.m_iLevelMin == item.m_iLevelMax)
        AppendSourceLabel(name, L"%ls +%d", item.m_iLevelMin);
    else if (item.m_iLevelMin == 0)
        AppendSourceLabel(name, L"%ls +%d%ls", item.m_iLevelMax, I18N::Game::Maximum);
    else if (item.m_iLevelMax == 255)
        AppendSourceLabel(name, L"%ls +%d%ls", item.m_iLevelMin, I18N::Game::Minimum);
    else
        AppendSourceLabel(name, L"%ls +%d~%d", item.m_iLevelMin, item.m_iLevelMax);
}

void AddMixOptionDescription(MixSourceLabel& name, const MIX_RECIPE_ITEM& item)
{
    if (item.m_iOptionMin == 0 && item.m_iOptionMax == 255)
        ;
    else if (item.m_iOptionMin == item.m_iOptionMax)
        AppendSourceLabel(name, L"%ls +%d%ls", item.m_iOptionMin, I18N::Game::Option385);
    else if (item.m_iOptionMin == 0)
        AppendSourceLabel(name, L"%ls +%d%ls%ls", item.m_iOptionMax, I18N::Game::Option385,
                            I18N::Game::Maximum);
    else if (item.m_iOptionMax == 255)
        AppendSourceLabel(name, L"%ls +%d%ls%ls", item.m_iOptionMin, I18N::Game::Option385,
                            I18N::Game::Minimum);
    else
        AppendSourceLabel(name, L"%ls +%d~%d%ls", item.m_iOptionMin, item.m_iOptionMax,
                            I18N::Game::Option385);
}

void AddMixCountDescription(MixSourceLabel& name, const MIX_RECIPE_ITEM& item)
{
    if (item.m_iCountMin == 0 && item.m_iCountMax == 255)
        AppendSourceLabel(name, L"%ls (%ls)", I18N::Game::RateIncrease);
    else if (item.m_iCountMin == item.m_iCountMax)
        AppendSourceLabel(name, L"%ls %d%ls", item.m_iCountMin, I18N::Game::Quantity);
    else if (item.m_iCountMin == 0)
        AppendSourceLabel(name, L"%ls %d%ls %ls", item.m_iCountMax, I18N::Game::Quantity, I18N::Game::Maximum);
    else if (item.m_iCountMax == 255)
        AppendSourceLabel(name, L"%ls %d%ls %ls", item.m_iCountMin, I18N::Game::Quantity, I18N::Game::Minimum);
    else
        AppendSourceLabel(name, L"%ls %d~%d%ls", item.m_iCountMin, item.m_iCountMax,
                            I18N::Game::Quantity);
}

void WriteMixSourceLabel(wchar_t* pszNameOut, MixSourceLabel& name, const MIX_RECIPE_ITEM& item)
{
    BOOL bPreName = FALSE;
    if (item.m_dwSpecialItem & RCP_SP_EXCELLENT)
    {
        mu_swprintf(pszNameOut, L"%ls %ls", I18N::Game::Excellent, name);
        bPreName = TRUE;
    }
    if (item.m_dwSpecialItem & RCP_SP_SETITEM)
    {
        mu_swprintf(pszNameOut, L"%ls %ls", I18N::Game::Set, name);
        bPreName = TRUE;
    }
    if (item.m_dwSpecialItem & RCP_SP_HARMONY)
    {
        mu_swprintf(pszNameOut, L"%ls %ls", I18N::Game::Improve, name);
        bPreName = TRUE;
    }
    if (item.m_dwSpecialItem & RCP_SP_SOCKETITEM)
    {
        mu_swprintf(pszNameOut, L"%ls %ls", I18N::Game::Socket, name);
        bPreName = TRUE;
    }
    if (bPreName == FALSE)
    {
        wcscpy(pszNameOut, name);
    }
}
}

int CMixRecipes::GetSourceName(int iItemNum, wchar_t* pszNameOut, int iNumMixItems, CMixItem* pMixItems)
{
    if (iNumMixItems < 0 || pszNameOut == NULL)
        return MIX_SOURCE_ERROR;
    if (iNumMixItems > 0 && pMixItems == NULL)
        return MIX_SOURCE_ERROR;

    MIX_RECIPE* pSimilarRecipe = GetMostSimilarRecipe();
    if (pSimilarRecipe == NULL)
        return MIX_SOURCE_ERROR;
    const int numSources = std::clamp<int>(pSimilarRecipe->m_iNumMixSoruces, 0, MAX_MIX_SOURCES);
    if (iItemNum < 0 || iItemNum >= numSources)
        return MIX_SOURCE_ERROR;

    MIX_RECIPE_ITEM* pMixRecipeItem = &pSimilarRecipe->m_MixSources[iItemNum];

    wchar_t szTempName[100]{};
    GetItemName(pMixRecipeItem->m_sTypeMin, pMixRecipeItem->m_iLevelMin, szTempName);

    const auto& item = *pMixRecipeItem;
    const bool specific = IsSpecificMixSource(item);
    if (!specific)
        SetMixSourceCategory(szTempName, item);

    if (item.m_iDurabilityMin == item.m_iDurabilityMax)
        AppendSourceLabel(szTempName, L"%ls(%d)", item.m_iDurabilityMin);
    if (!specific)
    {
        AddMixLevelDescription(szTempName, item);
        AddMixOptionDescription(szTempName, item);
    }
    AddMixCountDescription(szTempName, item);
    WriteMixSourceLabel(pszNameOut, szTempName, item);

    if (g_MixRecipeMgr.IsMixInit())
    {
        if (pMixRecipeItem->m_iCountMin == 0)
            return MIX_SOURCE_PARTIALLY;
        else
            return MIX_SOURCE_NO;
    }

    if (m_iMostSimilarMixSourceTest[iItemNum] == 0)
        return MIX_SOURCE_YES;
    else if (m_iMostSimilarMixSourceTest[iItemNum] < pMixRecipeItem->m_iCountMax)
    {
        if (pMixRecipeItem->m_iCountMin <= 1)
            return MIX_SOURCE_YES;
        else
            return MIX_SOURCE_PARTIALLY;
    }
    else
    {
        if (pMixRecipeItem->m_iCountMin == 0)
            return MIX_SOURCE_PARTIALLY;
        else
            return MIX_SOURCE_NO;
    }
}
