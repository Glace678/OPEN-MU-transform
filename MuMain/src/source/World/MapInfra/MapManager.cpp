// MapManager.cpp: implementation of the CMapManager class.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/w_MapProcess.h"
#include "World/MapInfra/WorldMetadata.h"
#include "World/MapInfra/WorldAssetManifest.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Camera/CameraMove.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Audio/DSPlaySound.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Data/DataHandler/LoadData.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Items/PersonalShopTitleImp.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Textures/ZzzTexture.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "GameLogic/Skills/SkillEffectMgr.h"
#include "Network/Server/WSclient.h"
#include "I18N/All.h"

CMapManager gMapManager;

CMapManager::CMapManager()  // OK
{
    this->WorldActive = -1;
}

CMapManager::~CMapManager()  // OK
{}

namespace World::Maps
{
namespace
{
struct WorldFiles
{
    int number;
    wchar_t name[32]{};
    wchar_t path[64]{};
};

void ClearWorldEntities()
{
    DeleteNpcs();
    DeleteMonsters();
    if (SceneFlag != CHARACTER_SCENE)
    {
        ClearItems();
        ClearCharacters(HeroKey);
    }
    RemoveAllShopTitleExceptHero();
    g_Direction.Init();
    g_Direction.HeroFallingDownInit();
    g_Direction.DeleteMonster();
    M39Kanturu3rd::Kanturu3rdInit();
    g_Direction.m_CKanturu.m_iKanturuState = 0;
    g_Direction.m_CKanturu.m_iMayaState = 0;
    g_Direction.m_CKanturu.m_iNightmareState = 0;
}

bool ValidateWorldFile(const WorldFiles& files, int decodedWorld)
{
    if (decodedWorld == -1 || decodedWorld == files.number)
        return true;

    wchar_t error[256];
    mu_swprintf(error, L"%ls file corrupted.", files.path);
    g_ErrorReport.Write(error);
    g_ErrorReport.Write(L"\r\n");
    MessageBox(g_hWnd, error, NULL, MB_OK);
    SendMessage(g_hWnd, WM_DESTROY, 0, 0);
    return false;
}

int GetAttributeVariant(const CMapManager& manager, int worldNumber, int crywolfState)
{
    if (manager.WorldActive == WD_30BATTLECASTLE && battleCastle::IsBattleCastleStart())
        return worldNumber * 10 + 2;
    if (manager.WorldActive == WD_34CRYWOLF_1ST)
    {
        if (crywolfState == CRYWOLF_OCCUPATION_STATE_OCCUPIED)
            return worldNumber * 10 + 1;
        if (crywolfState == CRYWOLF_OCCUPATION_STATE_WAR)
            return worldNumber * 10 + 2;
    }
    if (manager.WorldActive == WD_39KANTURU_3RD && M39Kanturu3rd::IsSuccessBattle())
        return worldNumber * 10 + 1;

    return worldNumber;
}

bool LoadWorldGeometry(WorldFiles& files, const CMapManager& manager, int crywolfState)
{
    mu_swprintf(files.path, L"Data\\%ls\\EncTerrain%d.map", files.name, files.number);
    if (!ValidateWorldFile(files, OpenTerrainMapping(files.path)))
        return false;
    if (manager.WorldActive == WD_73NEW_LOGIN_SCENE)
    {
        mu_swprintf(files.path, L"Data\\%ls\\CWScript%d.cws", files.name, files.number);
        CCameraMove::GetInstancePtr()->LoadCameraWalkScript(files.path);
    }

    const int attributes = GetAttributeVariant(manager, files.number, crywolfState);
    mu_swprintf(files.path, L"Data\\%ls\\EncTerrain%d.att", files.name, attributes);
    if (!ValidateWorldFile(files, OpenTerrainAttribute(files.path)))
        return false;

    mu_swprintf(files.path, L"Data\\%ls\\EncTerrain%d.obj", files.name, files.number);
    return ValidateWorldFile(files, OpenObjectsEnc(files.path));
}

const wchar_t* LightMapName(int activeWorld, int crywolfState)
{
    if (activeWorld == WD_30BATTLECASTLE && battleCastle::IsBattleCastleStart())
        return L"TerrainLight2.jpg";
    if (activeWorld == WD_34CRYWOLF_1ST)
    {
        if (crywolfState == CRYWOLF_OCCUPATION_STATE_OCCUPIED)
            return L"TerrainLight1.jpg";
        if (crywolfState == CRYWOLF_OCCUPATION_STATE_WAR)
            return L"TerrainLight2.jpg";
    }
    return L"TerrainLight.jpg";
}

void LoadWorldHeightAndLight(WorldFiles& files, int activeWorld, int crywolfState)
{
    mu_swprintf(files.path, L"%ls\\TerrainHeight.bmp", files.name);
    CreateTerrain(files.path, IsTerrainHeightExtMap(activeWorld));
    mu_swprintf(files.path, L"%ls\\%ls", files.name, LightMapName(activeWorld, crywolfState));
    OpenTerrainLight(files.path);
}
}
}

void CMapManager::LoadWorld(int requestedMap)
{
    using namespace World::Maps;
    constexpr int legacyDevilSquare = 32;
    if (requestedMap == legacyDevilSquare && WorldActive == legacyDevilSquare)
        requestedMap = WorldActive = WD_9DEVILSQUARE;

    if (g_MapProcess)
        g_MapProcess->ResetMapRuntimeState();
    DeleteObjects();
    ClearWorldEntities();
    Load();

    WorldFiles files{AssetWorldNumber(*this, requestedMap)};
    battleCastle::Init();
    mu_swprintf(files.name, L"World%d", files.number);

    const int crywolfState = M34CryWolf1st::IsCryWolf1stMVPStart();
    if (!LoadWorldGeometry(files, *this, crywolfState))
        return;

    LoadWorldHeightAndLight(files, WorldActive, crywolfState);
    if (!CreateWaterTerrain(WorldActive))
        Assets::LoadWorldTileAssets(*this, files.name, requestedMap);

    if (files.number != WD_73NEW_LOGIN_SCENE + 1 && files.number != WD_74NEW_CHARACTER_SCENE + 1)
    {
        g_pNewUIMiniMap->UnloadImages();
        g_pNewUIMiniMap->LoadImages(files.name);
    }
    CreateTerrainVBO();
}

void CMapManager::DeleteObjects()
{
    DestroyTerrainVBO();
    for (int i = MODEL_WORLD_OBJECT; i < MAX_WORLD_OBJECTS; i++)
    {
        Models[i].Release();
    }

    for (int i = 0; i < 16; i++)
    {
        for (int j = 0; j < 16; j++)
        {
            OBJECT_BLOCK* ob = &ObjectBlock[i * 16 + j];
            OBJECT*       o  = ob->Tail;
            while (1)
            {
                if (o != NULL)
                {
                    OBJECT* Temp = o->Prior;
                    DeleteObject(o, ob);
                    if (Temp == NULL)
                        break;
                    o = Temp;
                }
                else
                    break;
            }
            ob->Head = NULL;
            ob->Tail = NULL;
        }
    }

    for (int i = BITMAP_MAPTILE; i <= BITMAP_RAIN_CIRCLE_END; i++)
    {
        DeleteBitmap(i);
    }

    World::Maps::Assets::ReleaseWorldWeatherAssets();

    for (int i = 0; i < MAX_SPRITES; i++)
        Sprites[i].Live = false;
    for (int i = 0; i < MAX_BOIDS; i++)
        Boids[i].Live = false;
    for (int i = 0; i < MAX_FISHS; i++)
        Fishs[i].Live = false;
    for (int i = 0; i < MAX_LEAVES; i++)
        Leaves[i].Live = false;
    for (int i = 0; i < MAX_PARTICLES; i++)
        Particles[i].Live = false;
    for (int i = 0; i < MAX_POINTS; i++)
        Points[i].Live = false;
    for (int i = 0; i < MAX_JOINTS; i++)
        Joints[i].Live = false;
    for (int i = 0; i < MAX_OPERATES; i++)
        Operates[i].Live = false;
    for (int i = 0; i < MAX_EFFECTS; i++)
        Effects[i].Live = false;
    g_SkillEffects.DeleteAllEffects();
    ++Render::Effects::Step::mapGeneration;
}
