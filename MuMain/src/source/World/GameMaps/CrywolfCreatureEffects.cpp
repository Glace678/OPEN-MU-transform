// Purpose: Crywolf creature and altar visual hooks.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Crywolf encounter state, visuals and legacy client entry points.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "UI/Legacy/UIWindows.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Scenes/SceneCore.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Engine/Object/ZzzInterface.h"
#include "Audio/DSPlaySound.h"
#include "Render/Models/BoneManager.h"
#include "GameLogic/Events/Cinematic/CMVP1stDirection.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "UI/NewUI/NewUISystem.h"
#include "GameLogic/Skills/SkillManager.h"
#include "I18N/All.h"

extern void MonsterMoveSandSmoke(OBJECT* o);
extern void MonsterDieSandSmoke(OBJECT* o);
#include "UI/Legacy/UIControls.h"
#include "World/GameMaps/CrywolfState.h"

namespace
{
void RenderCrywolfAltarVisual(OBJECT* o)
{
    vec3_t          Light;
    constexpr float RotationSpeed = 0.01f;
    const float     fRotation1    = WorldTime * RotationSpeed;
    const float     fRotation2    = -fRotation1;
    float           Luminosity    = sinf(WorldTime * 0.002f) * 0.1f + 0.28f;
    float           Luminosity2   = sinf(WorldTime * 0.002f) * 0.04f + 0.2f;

    Vector(0.15f, 0.15f, Luminosity, Light);

    EnableAlphaBlend();

    if (g_isCharacterBuff(o, eBuff_CrywolfAltarContracted))
    {
        Vector(Luminosity2, Luminosity2, 0.05f, Light);
        Vector(0.09f, 0.09f, 0.04f, o->Light);

        CreateParticleFpsChecked(BITMAP_EFFECT, o->Position, o->Angle, o->Light);
        CreateParticleFpsChecked(BITMAP_EFFECT, o->Position, o->Angle, o->Light, 1);
    }
    if (g_isCharacterBuff(o, eBuff_CrywolfAltarOccufied))
    {
        Vector(Luminosity, 0.1f, 0.1f, Light);
    }
    if (g_isCharacterBuff(o, eBuff_CrywolfAltarDisable))
    {
        Vector(Luminosity, 0.1f, 0.1f, Light);
    }
    if (g_isCharacterBuff(o, eBuff_CrywolfAltarEnable) || g_isCharacterBuff(o, eBuff_CrywolfAltarAttempt))
    {
        Vector(0.15f, 0.15f, Luminosity, Light);
    }

    Vector(Light[0] * 2.0f, Light[1] * 2.0f, Light[2] * 2.0f, Light);

    RenderTerrainAlphaBitmap(BITMAP_MAGIC_CIRCLE, o->Position[0], o->Position[1], 2.8f, 2.8f, Light, fRotation1);
    RenderTerrainAlphaBitmap(BITMAP_MAGIC_CIRCLE, o->Position[0], o->Position[1], 3.6f, 3.6f, Light, fRotation2);
    DisableAlphaBlend();
}
}

bool M34CryWolf1st::RenderCryWolf1stMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsCyrWolf1st() && !(gMapManager.InDevilSquare()))
        return false;

    switch (o->Type)
    {
        case MODEL_CRYWOLF_ALTAR1:
        case MODEL_CRYWOLF_ALTAR2:
        case MODEL_CRYWOLF_ALTAR3:
        case MODEL_CRYWOLF_ALTAR4:
        case MODEL_CRYWOLF_ALTAR5: {
            RenderCrywolfAltarVisual(o);
        }
        break;
        case MODEL_BALGASS: {
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_CRY1ST_BALGAS_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_BALGAS_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_BALGAS_ATTACK2);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK3)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_BALGAS_SKILL1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK4)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_BALGAS_SKILL2);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_BALGAS_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;
        }
        break;
        case MODEL_DARK_ELF_1: {
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_CRY1ST_DARKELF_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_DARKELF_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_DARKELF_ATTACK2);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK3)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_DARKELF_SKILL1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK4)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_DARKELF_SKILL2);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_DARKELF_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;
        }
        break;
        case MODEL_BALLISTA: {
            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_TANKER_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_TANKER_DIE);
                }
            }

            if (!(o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_DIE))
                o->SubType = FALSE;
        }
        break;
        case MODEL_DEATH_SPIRIT: {
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_CRY1ST_DEATHSPIRIT_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_DEATHSPIRIT_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_DEATHSPIRIT_ATTACK2);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_DEATHSPIRIT_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;

            vec3_t Position, Light;
            int    dummy = rand() % 14;
            auto   Data  = (float)((float)dummy / (float)100);
            auto   Rot   = (float)(rand() % 360);
            Vector(1.0f, 1.0f, 1.0f, Light);
            BoneManager::GetBonePosition(o, L"Monster94_zx", Position);
            CreateSprite(BITMAP_DS_EFFECT, Position, 1.5f, Light, o);
            Vector(0.3f, 0.3f, 0.7f, Light);
            CreateSprite(BITMAP_LIGHT, Position, 3.5f + (Data * 5), Light, o);
            CreateSprite(BITMAP_LIGHT, Position, 3.5f + (Data * 5), Light, o);
            CreateSprite(BITMAP_LIGHT, Position, 3.5f + (Data * 5), Light, o);
            CreateSprite(BITMAP_DS_SHOCK, Position, 0.8f + Data, Light, o, Rot);

            BoneManager::GetBonePosition(o, L"Monster94_zx01", Position);
            Vector(0.1f, 0.0f, 0.6f, Light);
            CreateSprite(BITMAP_SHINY + 1, Position, 0.8f, Light, o, Rot);
            if (rand_fps_check(2))
            {
                Vector(0.7f, 0.7f, 1.0f, Light);
                CreateSprite(BITMAP_SHINY + 1, Position, 0.8f, Light, o, 360.f - Rot);
            }
            Vector(0.3f, 0.3f, 0.7f, Light);
            CreateSprite(BITMAP_LIGHT, Position, 1.5f, Light, o);
        }
            return true;
        case MODEL_BALRAM: {
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_CRY1ST_BALRAM_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_BALRAM_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_BALRAM_ATTACK2);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_BALRAM_DIE);
                }
            }
            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;
        }
            return true;
        case MODEL_SORAM: {
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_CRY1ST_SORAM_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SORAM_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SORAM_ATTACK2);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SORAM_DIE);
                }
            }
            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;
        }
            return true;
        case MODEL_WEREWOLF_HERO: {
            vec3_t Position, Light;

            if (o->CurrentAction != MONSTER01_DIE)
            {
                Vector(0.9f, 0.2f, 0.1f, Light);
                BoneManager::GetBonePosition(o, L"Monster95_Head", Position);
                CreateSprite(BITMAP_LIGHT, Position, 3.5f, Light, o);
            }

            Vector(0.9f, 0.2f, 0.1f, Light);
            //. Walking & Running Scene Processing
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(10))
                {
                    CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, Light);
                }
            }

            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_CRY1ST_WWOLF_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_WWOLF_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_WWOLF_ATTACK2);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_WWOLF_DIE);
                }
            }
            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;
        }
            return true;
        case MODEL_SOLAM: {
            vec3_t Position, Light;

            if (o->CurrentAction == MONSTER01_ATTACK2 && o->AnimationFrame >= 4.0f && o->AnimationFrame <= 6.0f)
            {
                float Matrix[3][4];
                AngleMatrix(o->Angle, Matrix);
                VectorRotate(o->Direction, Matrix, Position);

                Vector(1.f, 0.0f, 0.5f, Light);
                CreateEffect(MODEL_PIERCING2, o->Position, o->Angle, Light, 1);
            }
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_CRY1ST_SCOUT2_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SCOUT2_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SCOUT2_ATTACK2);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SCOUT2_DIE);
                }
            }
            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;
        }
            return true;
        case MODEL_VALAM: {
            vec3_t Position, Light;

            auto  Rotation   = (float)(rand() % 360);
            float Luminosity = sinf(WorldTime * 0.0012f) * 0.8f + 1.3f;

            float fScalePercent = 1.f;
            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
                fScalePercent = .5f;

            BoneManager::GetBonePosition(o, L"Monster96_Center", Position);
            Vector(Luminosity * 0.f, Luminosity * 0.5f, Luminosity * 0.1f, Light);
            CreateSprite(BITMAP_LIGHT, Position, fScalePercent, Light, o);

            Vector(0.5f, 0.5f, 0.5f, Light);

            BoneManager::GetBonePosition(o, L"Monster96_Top", Position);
            CreateSprite(BITMAP_SHINY + 1, Position, 0.5f * fScalePercent, Light, o, Rotation);
            CreateSprite(BITMAP_SHINY + 1, Position, 0.5f * fScalePercent, Light, o, 360.f - Rotation);

            BoneManager::GetBonePosition(o, L"Monster96_Bottom", Position);
            CreateSprite(BITMAP_SHINY + 1, Position, 0.5f * fScalePercent, Light, o, Rotation);
            CreateSprite(BITMAP_SHINY + 1, Position, 0.5f * fScalePercent, Light, o, 360.f - Rotation);

            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_CRY1ST_SCOUT3_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SCOUT3_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SCOUT3_ATTACK2);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SCOUT3_DIE);
                }
            }

            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;
        }
            return true;
        case MODEL_SCOUT: {
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(15))
                    PlayBuffer(static_cast<ESound>(SOUND_CRY1ST_SCOUT1_MOVE1 + rand() % 2));
            }
            else if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SCOUT1_ATTACK1);
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SCOUT1_ATTACK2);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE)
            {
                if (o->SubType == FALSE)
                {
                    o->SubType = TRUE;
                    PlayBuffer(SOUND_CRY1ST_SCOUT1_DIE);
                }
            }
            if (o->CurrentAction == MONSTER01_STOP1 || o->CurrentAction == MONSTER01_STOP2)
                o->SubType = FALSE;
        }
            return true;
    }
    return false;
}
