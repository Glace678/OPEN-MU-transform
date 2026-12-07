#include "stdafx.h"
#include "Core/Time/FrameScaling.h"
#include "UI/Legacy/UIWindows.h"
#include "UI/Legacy/UIManager.h"
#include "Audio/DSPlaySound.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/SceneUBO.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Character/CSParts.h"

#include "World/MapInfra/MapManager.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "Render/Models/BoneManager.h"

#include "Guild/GuildCache.h"
#include "Engine/Object/ZzzInterface.h"
#include "Camera/CameraProjection.h"

extern int   WaterTextureNumber;
extern char* NUM_MUSIC;
#include "World/GameMaps/BattleCastleRuntime.h"

namespace battleCastle
{
using namespace detail;

detail::BattleCastleRuntime detail::runtime;

void ResetRuntimeState()
{
    runtime = {};
}
bool IsBattleCastleStart(void)
{
    return runtime.active;
}
void SetBattleCastleStart(bool bResult)
{
    runtime.active       = bResult;

    if (gMapManager.WorldActive != -1 &&
        gMapManager.InBattleCastle())
    {
        wchar_t FileName[64];
        wchar_t WorldName[32];

        mu_swprintf(WorldName, L"World%d", gMapManager.WorldActive + 1);
        if (runtime.active)
        {
            mu_swprintf(FileName, L"Data\\%ls\\EncTerrain%d.att", WorldName, (gMapManager.WorldActive + 1) * 10 + 2);
            OpenTerrainAttribute(FileName);

            mu_swprintf(FileName, L"%ls\\TerrainLight2.jpg", WorldName);
            OpenTerrainLight(FileName);
        }
        else
        {
            mu_swprintf(FileName, L"Data\\%ls\\EncTerrain%d.att", WorldName, gMapManager.WorldActive + 1);
            OpenTerrainAttribute(FileName);

            mu_swprintf(FileName, L"%ls\\TerrainLight.jpg", WorldName);
            OpenTerrainLight(FileName);  // #MG-31: actually reload normal light on battle end
        }

        runtime.lastMusicTime = 0;
    }
}
bool detail::InArea(float x, float y, vec3_t Position, float Range)
{
    float dx       = x - Position[0];
    float dy       = y - Position[1];
    float Distance = sqrtf(dx * dx + dy * dy);
    if (Distance <= Range)
        return true;
    return false;
}

void CollisionHeroCharacter(vec3_t Position, float Range, int AniType)
{
    OBJECT* o = &Hero->Object;

    if (InArea(Position[0], Position[1], o->Position, Range) && o->CurrentAction != AniType)
    {
        //            if ( Range<=350.f && rand()%(int)(100-(Range-350.f)/10) )
        if (Hero->Helper.Type == MODEL_HORN_OF_FENRIR && AniType == PLAYER_HIGH_SHOCK)
        {
            SetAction_Fenrir_Damage(Hero, o);
            SendRequestAction(Hero->Object, AniType);
        }
        else
        {
            SetAction(o, AniType);
            SendRequestAction(Hero->Object, AniType);
        }
    }
}

void CollisionTempCharacter(vec3_t Position, float Range, int AniType)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
    {
        OBJECT* o = &CharactersClient[i].Object;
        if (o->Live && (o->Kind == KIND_TMP) && o->Type == MODEL_PLAYER && o->CurrentAction != AniType)
        {
            if (InArea(Position[0], Position[1], o->Position, Range))
            {
                //                    if ( Range<=350.f && rand()%(int)(100-(Range-350.f)/10) )
                {
                    SetAction(o, AniType);
                }
            }
        }
    }
}

namespace
{
bool SiegePropCollides(const OBJECT& target, const OBJECT& effect, float range)
{
    if (!target.Live || target.HiddenMesh != -1 || !target.m_bCollisionCheck)
        return false;

    const float dx = effect.Position[0] - target.Position[0];
    const float dy = effect.Position[1] - target.Position[1];
    return std::sqrt(dx * dx + dy * dy) <= range;
}

void ApplySiegePropContact(OBJECT& target, bool groundContact)
{
    if (target.ExtState != 0)
        return;

    // Fortification effects call this from the engine's 25 Hz EffectStep pass.
    // Other callers use the same reference-frame conversion.
    target.Timer += Core::Time::ScaleLinearStep(groundContact ? 0.3f : 1.0f, FPS_ANIMATION_FACTOR);
    if (target.Timer >= 5.0f)
        target.ExtState = 99;
}
}

bool CollisionEffectToObject(OBJECT* eff, float Range, float RangeZ, bool bCollisionGround, bool)
{
    constexpr int blockSize = 16;
    const auto x = static_cast<int>(eff->Position[0] / (blockSize * TERRAIN_SCALE));
    const auto y = static_cast<int>(eff->Position[1] / (blockSize * TERRAIN_SCALE));
    if (x < 0 || y < 0 || x >= blockSize || y >= blockSize)
        return false;

    const auto& block = ObjectBlock[x * blockSize + y];
    for (auto* o = block.Head; o; o = o->Next)
    {
        if (!SiegePropCollides(*o, *eff, Range))
            continue;
        if (!bCollisionGround && !(std::abs(eff->Position[2] - o->Position[2]) < RangeZ))
            continue;

        ApplySiegePropContact(*o, bCollisionGround);
        if (!bCollisionGround)
        {
            eff->LifeTime = 15;
            eff->SubType = 99;
            eff->HiddenMesh = 99;
        }
        return true;
    }
    return false;
}

bool detail::CalcDistanceChrToChr(OBJECT* o, BYTE Type, float fRange)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; i++)
    {
        CHARACTER* tc = &CharactersClient[i];
        OBJECT*    to = &tc->Object;
        if (to->Kind == KIND_PLAYER && to->Type == MODEL_PLAYER && to->Visible == true)
        {
            if (Type == 0)
            {
                float dx = o->Position[0] - to->Position[0];
                float dy = o->Position[1] - to->Position[1];
                if (dx < fRange && dy < 100)
                    return true;
            }
            else if (Type == 1)
            {
                float dx = fabs(o->Position[0] - to->Position[0]);
                float dy = o->Position[1] - to->Position[1];
                if (dx < 1 && dy > 0 && dy < fRange)
                {
                    return true;
                }
            }
            else if (Type == 2)
            {
                float dx       = o->Position[0] - to->Position[0];
                float dy       = o->Position[1] - to->Position[1];
                float Distance = sqrtf(dx * dx + dy * dy);
                if (Distance < fRange)
                    return true;
            }
        }
    }
    return false;
}
void SetCastleGate_Attribute(int x, int y, BYTE Operator, bool bAllClear)
{
    for (int i = 0; i < 6; ++i)
    {
        if (bAllClear == true)
        {
            DWORD wall = TerrainWall[(g_byGateLocation[i][1] + 1) * TERRAIN_SIZE + (g_byGateLocation[i][0])];
            if ((wall & TW_NOMOVE) == TW_NOMOVE)
            {
                AddTerrainAttributeRange(g_byGateLocation[i][0] - 1, g_byGateLocation[i][1] + 1, 4, 1, TW_NOMOVE,
                                         Operator);
            }
        }
        else
        {
            if (x == g_byGateLocation[i][0] && y == g_byGateLocation[i][1])
            {
                AddTerrainAttributeRange(g_byGateLocation[i][0] - 1, g_byGateLocation[i][1] + 1, 4, 1, TW_NOMOVE,
                                         Operator);
                return;
            }
        }
    }
}

void RenderAurora(int Type, int RenderType, float x, float y, float sx, float sy, vec3_t Light)
{
    float Luminosity = sinf(WorldTime * 0.0015f) * 0.3f + 0.7f;

    if (RenderType == RENDER_DARK)
    {
        EnableAlphaBlendMinus();
        Vector(Luminosity, Luminosity, Luminosity, Light);
    }
    else
    {
        EnableAlphaBlend();
        Vector(Luminosity * Light[0], Luminosity * Light[1], Luminosity * Light[2], Light);
    }

    RenderTerrainAlphaBitmap(Type, x, y, sx, sy, Light, WorldTime * 0.01f);

    if (RenderType == RENDER_DARK)
    {
        Luminosity = 1.f - Luminosity;
        Vector(Luminosity * Light[0], Luminosity * Light[1], Luminosity * Light[2], Light);
    }
    RenderTerrainAlphaBitmap(Type, x, y, sx, sy, Light, -WorldTime * 0.01f);
}

void SetBuildTimeLocation(OBJECT* o)
{
    if (gMapManager.InBattleCastle() && o->Type == MODEL_LIFE_STONE && o->m_byBuildTime < 5)
    {
        BuildTime bt;

        VectorCopy(o->Position, bt.m_vPosition);
        bt.m_vPosition[2] += o->BoundingBoxMax[2] + 100.f;
        bt.m_byBuildTime = o->m_byBuildTime;
        runtime.buildTimes.push_back(bt);
    }
}

void RenderBuildTimes(void)
{
    for (auto& bt : runtime.buildTimes)
    {
        int ScreenX, ScreenY;
        int Width = 50, Height = 2;
        CameraProjection::WorldToScreen(g_Camera, bt.m_vPosition, &ScreenX, &ScreenY);
        ScreenX -= (int)(Width / 2);

        int Time = bt.m_byBuildTime / 5.f * (int)Width;
        RenderBar(ScreenX, ScreenY + 12, Width, Height, (float)Time);

    }
}

void Init(void)
{
    if (gMapManager.InBattleCastle() == false)
        return;

    runtime.guardAi    = 0;
    runtime.lastMusicTime = 0;
    //        SetBattleCastleStart ( false );

    vec3_t Angle, Position;
    Vector(0.f, 0.f, 0.f, Angle);
    Vector(0.f, 0.f, 0.f, Position);

    SocketClient->ToGameServer()->SendGuildLogoOfCastleOwnerRequest();

    OpenMonsterModel(MONSTER_MODEL_BATTLE_GUARD2);

    constexpr float zOffset = 80.f;

    Position[0] = 65 * TERRAIN_SCALE;
    Position[1] = 113 * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]) + zOffset;
    CreateObject(MODEL_BATTLE_GUARD2, Position, Angle);

    Position[0] = 71 * TERRAIN_SCALE;
    Position[1] = 113 * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]) + zOffset;
    CreateObject(MODEL_BATTLE_GUARD2, Position, Angle);

    Position[0] = 91 * TERRAIN_SCALE;
    Position[1] = 113 * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]) + zOffset;
    CreateObject(MODEL_BATTLE_GUARD2, Position, Angle);

    Position[0] = 97 * TERRAIN_SCALE;
    Position[1] = 113 * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]) + zOffset;
    CreateObject(MODEL_BATTLE_GUARD2, Position, Angle);

    Position[0] = 117 * TERRAIN_SCALE;
    Position[1] = 113 * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]) + zOffset;
    CreateObject(MODEL_BATTLE_GUARD2, Position, Angle);

    Position[0] = 123 * TERRAIN_SCALE;
    Position[1] = 113 * TERRAIN_SCALE;
    Position[2] = RequestTerrainHeight(Position[0], Position[1]) + zOffset;
    CreateObject(MODEL_BATTLE_GUARD2, Position, Angle);
}
void InitGateAttribute(void)
{
    if (runtime.gatePresent == false)
    {
        SetCastleGate_Attribute(0, 0, 0, true);
    }
}

void InitEtcSetting(void)
{
    runtime.lifeStonePosition[0] = 0.f;
    runtime.lifeStonePosition[1] = 0.f;

    InitGateAttribute();
    runtime.gatePresent = false;
}

void StartFog(vec3_t Color)
{
    if (!g_CoreProfile)
    {
        EnableFog();

        glFogfv(GL_FOG_COLOR, Color);
        glFogf(GL_FOG_MODE, GL_LINEAR);
        glFogf(GL_FOG_START, 2000.f);
        glFogf(GL_FOG_END, 2700.f);
    }

    // Shaders read fog from SceneUBO, not GL fixed-function state - mirror the legacy
    // glFog* values so this event's close fog is visible on shader-rendered geometry.
    // Called every frame after BeginOpengl() (MainScene.cpp), so this
    // override only needs to last for the rest of the current frame.
    SceneUBO::Instance().SetFog(2000.f, 2700.f, Color, true);
}

void EndFog(void)
{
    DisableFog();

    // Mirrors the GL disable 1:1 - BeginOpengl() re-syncs SceneUBO fog from FogEnable/
    // FogColor at the start of next frame, same as it does for GL_FOG.
    SceneUBO::Instance().SetFogEnabled(false);
}
}
