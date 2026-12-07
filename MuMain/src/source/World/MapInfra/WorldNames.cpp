// Purpose: resolve localized map display names.
// Entry points: CMapManager::GetMapName.
// Collaborators: dynamic localization and world capability queries.
// Invariant: lookups read the active locale at call time.
#include "stdafx.h"
#include "World/MapInfra/MapManager.h"
#include "GameLogic/Quests/GM3rdChangeUp.h"
#include "I18N/All.h"
#include <array>

namespace
{
struct NameBinding
{
    int world;
    const wchar_t** localizedText;
};

constexpr NameBinding PriorityNames[]{
    {WD_34CRYWOLF_1ST, &I18N::Game::CrywolfFortress}, {WD_33AIDA, &I18N::Game::Aida},
    {WD_37KANTURU_1ST, &I18N::Game::Kanturu}, {WD_38KANTURU_2ND, &I18N::Game::Kanturu3},
    {WD_39KANTURU_3RD, &I18N::Game::RefineryTower}, {WD_40AREA_FOR_GM, &I18N::Game::GMSummonZone},
    {WD_51HOME_6TH_CHAR, &I18N::Game::Elveland}, {WD_57ICECITY, &I18N::Game::LaCleon},
    {WD_58ICECITY_BOSS, &I18N::Game::Hatchery},
};

constexpr NameBinding ExpansionNames[]{
    {WD_56MAP_SWAMP_OF_QUIET, &I18N::Game::SwampOfPeace}, {WD_62SANTA_TOWN, &I18N::Game::SantaSVillage},
    {WD_64DUELARENA, &I18N::Game::Colosseum}, {WD_63PK_FIELD, &I18N::Game::Vulcanus},
    {WD_79UNITEDMARKETPLACE, &I18N::Game::LorenMarket}, {WD_80KARUTAN1, &I18N::Game::Karutan},
    {WD_81KARUTAN2, &I18N::Game::Karutan},
};

template<std::size_t Count>
const wchar_t* NameFromTable(const NameBinding (&bindings)[Count], int world)
{
    for (const auto& binding : bindings)
    {
        if (binding.world == world)
            return *binding.localizedText;
    }
    return nullptr;
}
}

const wchar_t* CMapManager::GetMapName(int iMap)
{
    if (const auto* name = NameFromTable(PriorityNames, iMap))
        return name;
    if (gMapManager.InBattleCastle(iMap))
        return I18N::Game::ValleyOfLoren;
    if (iMap == WD_31HUNTING_GROUND)
        return I18N::Game::LandOfTrials;
    if (InChaosCastle(iMap))
        return I18N::Game::ChaosCastle;
    if (InHellas(iMap))
        return InHiddenHellas(iMap) ? I18N::Game::LostKalima : I18N::Game::Kalima;
    if (InBloodCastle(iMap))
        return I18N::Game::BloodCastle;
    if (iMap == WD_10HEAVEN)
        return I18N::Game::Lookup(55);
    if (iMap == 32)
        return I18N::Game::DevilSquare;
    if (SEASON3A::CGM3rdChangeUp::Instance().IsBalgasBarrackMap())
        return I18N::Game::BalgassBarrack;
    if (SEASON3A::CGM3rdChangeUp::Instance().IsBalgasRefugeMap())
        return I18N::Game::BalgassRestingPlace;
    if (iMap >= WD_45CURSEDTEMPLE_LV1 && iMap <= WD_45CURSEDTEMPLE_LV6)
        return I18N::Game::IllusionTemple;
    if (iMap >= WD_65DOPPLEGANGER1 && iMap <= WD_68DOPPLEGANGER4)
        return I18N::Game::Doppelganger;
    if (iMap >= WD_69EMPIREGUARDIAN1 && iMap <= WD_72EMPIREGUARDIAN4)
        return I18N::Game::Varka;
    if (const auto* name = NameFromTable(ExpansionNames, iMap))
        return name;
    return I18N::Game::Lookup(30 + iMap);
}
