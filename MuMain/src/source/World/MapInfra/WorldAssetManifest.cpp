// Purpose: bind authored asset palettes to numeric world IDs.
// Entry points: LoadMapPalette.
// Collaborators: the grouped palette modules and ENUM_WORLD.
// Invariant: world alias palettes have one immutable handler.
#include "stdafx.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/WorldAssetManifest.h"

#include <array>

namespace World::Maps::Assets
{
namespace
{
using Loader = void (*)();

constexpr std::array<Loader, NUM_WD> MakeLoaders()
{
    std::array<Loader, NUM_WD> loaders{};
    loaders[WD_0LORENCIA] = LoadLorenciaFauna;
    loaders[WD_1DUNGEON] = LoadDungeonFauna;
    loaders[WD_4LOSTTOWER] = LoadDungeonFauna;
    loaders[WD_2DEVIAS] = LoadDeviasPortals;
    loaders[WD_3NORIA] = LoadNoriaPortals;
    loaders[WD_5UNKNOWN] = LoadMeteoAndBossProps;
    loaders[WD_6STADIUM] = LoadStadiumInsects;
    loaders[WD_7ATLANSE] = LoadAtlansWaterAndFish;
    loaders[WD_67DOPPLEGANGER3] = LoadAtlansWaterAndFish;
    loaders[WD_8TARKAN] = LoadTarkanDesert;
    loaders[WD_10HEAVEN] = LoadIcarusClouds;
    loaders[WD_11BLOODCASTLE1] = LoadBloodCastleProps;
    loaders[WD_11BLOODCASTLE1 + 1] = LoadBloodCastleProps;
    loaders[WD_11BLOODCASTLE1 + 2] = LoadBloodCastleProps;
    loaders[WD_11BLOODCASTLE1 + 3] = LoadBloodCastleProps;
    loaders[WD_11BLOODCASTLE1 + 4] = LoadBloodCastleProps;
    loaders[WD_11BLOODCASTLE1 + 5] = LoadBloodCastleProps;
    loaders[WD_11BLOODCASTLE1 + 6] = LoadBloodCastleProps;
    loaders[WD_52BLOODCASTLE_MASTER_LEVEL] = LoadBloodCastleProps;
    loaders[WD_34CRYWOLF_1ST] = LoadCrywolfEvent;
    loaders[WD_30BATTLECASTLE] = LoadCastleSiegeProps;
    loaders[WD_31HUNTING_GROUND] = LoadLandOfTrialsProps;
    loaders[WD_33AIDA] = LoadAidaProps;
    loaders[WD_68DOPPLEGANGER4] = LoadDoppelgangerRainClouds;
    loaders[WD_37KANTURU_1ST] = LoadKanturuOutskirts;
    loaders[WD_38KANTURU_2ND] = LoadKanturuRefinery;
    loaders[WD_39KANTURU_3RD] = LoadKanturuCore;
    loaders[WD_45CURSEDTEMPLE_LV1] = LoadIllusionTemple;
    loaders[WD_45CURSEDTEMPLE_LV2] = LoadIllusionTemple;
    loaders[WD_45CURSEDTEMPLE_LV3] = LoadIllusionTemple;
    loaders[WD_45CURSEDTEMPLE_LV4] = LoadIllusionTemple;
    loaders[WD_45CURSEDTEMPLE_LV5] = LoadIllusionTemple;
    loaders[WD_45CURSEDTEMPLE_LV6] = LoadIllusionTemple;
    loaders[WD_41CHANGEUP3RD_1ST] = LoadBalgassBarracks;
    loaders[WD_42CHANGEUP3RD_2ND] = LoadBalgassRestingPlace;
    loaders[WD_51HOME_6TH_CHAR] = LoadElbeland;
    loaders[WD_66DOPPLEGANGER2] = LoadDoppelgangerLava;
    loaders[WD_63PK_FIELD] = LoadVulcanus;
    loaders[WD_56MAP_SWAMP_OF_QUIET] = LoadSwampOfPeace;
    loaders[WD_65DOPPLEGANGER1] = LoadDoppelgangerSnow;
    loaders[WD_57ICECITY] = LoadRaklion;
    loaders[WD_58ICECITY_BOSS] = LoadRaklion;
    loaders[WD_69EMPIREGUARDIAN1] = LoadEmpireGuardian;
    loaders[WD_70EMPIREGUARDIAN2] = LoadEmpireGuardian;
    loaders[WD_71EMPIREGUARDIAN3] = LoadEmpireGuardian;
    loaders[WD_72EMPIREGUARDIAN4] = LoadEmpireGuardian;
    loaders[WD_73NEW_LOGIN_SCENE] = LoadLoginSceneLights;
    loaders[WD_74NEW_CHARACTER_SCENE] = LoadLoginSceneLights;
    loaders[WD_55LOGINSCENE] = LoadLegacyLoginScene;
#ifdef ASG_ADD_KARUTAN_MONSTERS
    loaders[WD_80KARUTAN1] = LoadKarutan;
    loaders[WD_81KARUTAN2] = LoadKarutan;
#endif
    return loaders;
}

constexpr auto loaders = MakeLoaders();
}

void LoadMapPalette(int world)
{
    if (world < 0 || world >= NUM_WD)
        return;
    if (const auto loader = loaders[static_cast<std::size_t>(world)])
        loader();
}
}
