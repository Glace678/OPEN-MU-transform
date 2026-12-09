// Purpose: describe map-specific asset palette loaders.
// Entry points: LoadMapPalette and palette functions.
// Collaborators: map metadata and grouped asset manifests.
// Invariant: each world occupies a distinct slot.
#pragma once

class CMapManager;

namespace World::Maps::Assets
{
void LoadMapPalette(int world);
void LoadWorldTileAssets(CMapManager& manager, const wchar_t* worldName, int requestedMap);
void LoadWorldShineTexture();
void ReleaseWorldWeatherAssets();
void LoadLorenciaFauna();
void LoadDungeonFauna();
void LoadDeviasPortals();
void LoadNoriaPortals();
void LoadMeteoAndBossProps();
void LoadStadiumInsects();
void LoadAtlansWaterAndFish();
void LoadTarkanDesert();
void LoadIcarusClouds();
void LoadBloodCastleProps();
void LoadCrywolfEvent();
void LoadCastleSiegeProps();
void LoadLandOfTrialsProps();
void LoadAidaProps();
void LoadDoppelgangerRainClouds();
void LoadKanturuOutskirts();
void LoadKanturuRefinery();
void LoadKanturuCore();
void LoadIllusionTemple();
void LoadBalgassBarracks();
void LoadBalgassRestingPlace();
void LoadElbeland();
void LoadDoppelgangerLava();
void LoadVulcanus();
void LoadSwampOfPeace();
void LoadDoppelgangerSnow();
void LoadRaklion();
void LoadEmpireGuardian();
void LoadLoginSceneLights();
void LoadLegacyLoginScene();
#ifdef ASG_ADD_KARUTAN_MONSTERS
void LoadKarutan();
#endif
}
