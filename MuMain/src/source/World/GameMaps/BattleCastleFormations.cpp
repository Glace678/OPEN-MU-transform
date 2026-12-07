// Purpose: Siege guild formation, fog and map overlays.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Siege map runtime state, models and the active world.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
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

bool SettingBattleFormation(CHARACTER* c, eBuffState state)
{
    if (gMapManager.InBattleCastle() == false)
        return false;

    if (state == eBuff_CastleRegimentAttack1)
    {
        if (c->EtcPart == PARTS_DEFENSE_TEAM_MARK)
        {
            DeleteParts(c);
        }
        c->EtcPart = PARTS_ATTACK_TEAM_MARK;
    }

    else if (state == eBuff_CastleRegimentAttack2)
    {
        if (c->EtcPart == PARTS_DEFENSE_TEAM_MARK)
        {
            DeleteParts(c);
        }
        c->EtcPart = PARTS_ATTACK_TEAM_MARK2;
    }
    else if (state == eBuff_CastleRegimentAttack3)
    {
        if (c->EtcPart == PARTS_DEFENSE_TEAM_MARK)
        {
            DeleteParts(c);
        }
        c->EtcPart = PARTS_ATTACK_TEAM_MARK3;
    }
    else if (state == eBuff_CastleRegimentDefense)
    {
        if (c->EtcPart == PARTS_ATTACK_TEAM_MARK || c->EtcPart == PARTS_ATTACK_TEAM_MARK2 ||
            c->EtcPart == PARTS_ATTACK_TEAM_MARK3)
        {
            DeleteParts(c);
        }
        c->EtcPart = PARTS_DEFENSE_TEAM_MARK;
    }
    else if (c->EtcPart == PARTS_ATTACK_TEAM_MARK || c->EtcPart == PARTS_DEFENSE_TEAM_MARK ||
             c->EtcPart == PARTS_ATTACK_TEAM_MARK2 || c->EtcPart == PARTS_ATTACK_TEAM_MARK3)
    {
        DeleteParts(c);
        return false;
    }
    return true;
}

bool GetGuildMaster(CHARACTER* c)
{
    if (c->GuildMarkIndex < 0 || c->GuildMarkIndex >= MAX_MARKS)
        return false;

    if (wcscmp(GuildMark[c->GuildMarkIndex].GuildName, L"") == 0)
        return false;
    if (wcscmp(GuildMark[c->GuildMarkIndex].UnionName, L"") == 0 && c->GuildStatus != G_MASTER)
        return false;
    if (wcscmp(GuildMark[c->GuildMarkIndex].UnionName, GuildMark[c->GuildMarkIndex].GuildName) == 0 &&
        c->GuildStatus != G_MASTER)
        return false;

    return true;
}

void SettingBattleKing(CHARACTER* c)
{
    OBJECT* o = &c->Object;

    if (GetGuildMaster(c) == false)
        return;

    if (g_isCharacterBuff(o, eBuff_CastleRegimentAttack1))
    {
        DeleteParts(c);
        c->EtcPart = PARTS_ATTACK_KING_TEAM_MARK;
    }
    else if (g_isCharacterBuff(o, eBuff_CastleRegimentAttack2))
    {
        DeleteParts(c);
        c->EtcPart = PARTS_ATTACK_KING_TEAM_MARK2;
    }
    else if (g_isCharacterBuff(o, eBuff_CastleRegimentAttack3))
    {
        DeleteParts(c);
        c->EtcPart = PARTS_ATTACK_KING_TEAM_MARK3;
    }
    else if (g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
    {
        DeleteParts(c);
        c->EtcPart = PARTS_DEFENSE_KING_TEAM_MARK;
    }
}

void DeleteBattleFormation(CHARACTER* c, eBuffState state)
{
    if (gMapManager.InBattleCastle() == false)
        return;

    if (state != eBuff_CastleRegimentAttack1 && state != eBuff_CastleRegimentAttack2 &&
        state != eBuff_CastleRegimentAttack3 && state != eBuff_CastleRegimentDefense)
    {
        return;
    }

    OBJECT* o = &c->Object;

    if (g_isCharacterBuff(o, eBuff_CastleRegimentAttack1) || g_isCharacterBuff(o, eBuff_CastleRegimentAttack2) ||
        g_isCharacterBuff(o, eBuff_CastleRegimentAttack3) || g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
    {
        if (c->EtcPart == PARTS_DEFENSE_TEAM_MARK || c->EtcPart == PARTS_ATTACK_TEAM_MARK ||
            c->EtcPart == PARTS_ATTACK_TEAM_MARK2 || c->EtcPart == PARTS_ATTACK_TEAM_MARK3)
        {
            DeleteParts(c);
        }
    }
}

void ChangeBattleFormation(wchar_t* GuildName, bool bEffect)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && o->Visible)
        {
            DeleteParts(c);
            if (c->GuildMarkIndex >= 0 && c->GuildMarkIndex < MAX_MARKS &&
                wcscmp(GuildMark[c->GuildMarkIndex].UnionName, GuildName) == 0)
            {
                // _buffwani_
                g_TokenCharacterBuff(o, eBuff_CastleRegimentDefense);
                c->EtcPart = PARTS_DEFENSE_TEAM_MARK;
            }
            // _buffwani_
            else if (g_isCharacterBuff(o, eBuff_CastleRegimentAttack1) ||
                     g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
            {
                if (g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
                    g_CharacterUnRegisterBuff(o, eBuff_CastleRegimentDefense);

                g_CharacterRegisterBuff(o, eBuff_CastleRegimentAttack1);
                c->EtcPart = PARTS_ATTACK_TEAM_MARK;
            }
            else if (g_isCharacterBuff(o, eBuff_CastleRegimentAttack2) ||
                     g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
            {
                if (g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
                    g_CharacterUnRegisterBuff(o, eBuff_CastleRegimentDefense);

                g_CharacterRegisterBuff(o, eBuff_CastleRegimentAttack2);
                c->EtcPart = PARTS_ATTACK_TEAM_MARK2;
            }
            else if (g_isCharacterBuff(o, eBuff_CastleRegimentAttack3) ||
                     g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
            {
                if (g_isCharacterBuff(o, eBuff_CastleRegimentDefense))
                    g_CharacterUnRegisterBuff(o, eBuff_CastleRegimentDefense);

                g_CharacterRegisterBuff(o, eBuff_CastleRegimentAttack3);
                c->EtcPart = PARTS_ATTACK_TEAM_MARK3;
            }
        }
    }
}

void CreateBattleCastleCharacter_Visual(CHARACTER* c, OBJECT* o)
{
    if (gMapManager.InBattleCastle() == false)
        return;
    if (IsBattleCastleStart() == false)
        return;

    if (o->Visible == false)
        return;

    CreateGuardStoneHealingVisual(c, 380.f);
}

void DeleteTmpCharacter(void)
{
    for (int i = 0; i < MAX_CHARACTERS_CLIENT; ++i)
    {
        CHARACTER* c = &CharactersClient[i];
        OBJECT*    o = &c->Object;
        if (o->Live && o->Kind == KIND_TMP)
        {
            o->Live = false;
            BoneManager::UnregisterBone(c);

            for (int j = 0; j < MAX_MOUNTS; j++)
            {
                OBJECT* b = &Mounts[j];
                if (b->Live && b->Owner == o)
                    b->Live = false;
            }
            DeletePet(c);
            DeleteCloth(c, o);
            DeleteParts(c);
        }
    }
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

void RenderBaseSmoke(void)
{
    if (gMapManager.InBattleCastle() == false)
        return;
    if (IsBattleCastleStart() == false)
        return;

    EnableAlphaTest();

    glColor3f(0.3f, 0.3f, 0.25f);
    float WindX2 = (float)((int)WorldTime % 100000) * 0.0005f;
    RenderBitmapUV(BITMAP_CHROME + 3, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f, WindX2, 0.f,
                   3.f, 2.f);
    EnableAlphaBlend();
    float WindX = (float)((int)WorldTime % 100000) * 0.0002f;
    RenderBitmapUV(BITMAP_CHROME + 2, 0.f, 0.f, (float)REFERENCE_WIDTH, (float)REFERENCE_HEIGHT - 45.f, WindX, 0.f,
                   0.3f, 0.3f);
}
}
