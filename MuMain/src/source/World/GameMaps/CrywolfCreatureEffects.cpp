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
struct StandardMonsterSoundSet
{
    ESound moveBase;
    ESound attack1;
    ESound attack2;
    ESound die;
};

struct BossMonsterSoundSet
{
    ESound moveBase;
    ESound attack1;
    ESound attack2;
    ESound skill1;
    ESound skill2;
    ESound die;
};

constexpr BossMonsterSoundSet kBalgassSounds = {
    SOUND_CRY1ST_BALGAS_MOVE1,
    SOUND_CRY1ST_BALGAS_ATTACK1,
    SOUND_CRY1ST_BALGAS_ATTACK2,
    SOUND_CRY1ST_BALGAS_SKILL1,
    SOUND_CRY1ST_BALGAS_SKILL2,
    SOUND_CRY1ST_BALGAS_DIE,
};

constexpr BossMonsterSoundSet kDarkElfSounds = {
    SOUND_CRY1ST_DARKELF_MOVE1,
    SOUND_CRY1ST_DARKELF_ATTACK1,
    SOUND_CRY1ST_DARKELF_ATTACK2,
    SOUND_CRY1ST_DARKELF_SKILL1,
    SOUND_CRY1ST_DARKELF_SKILL2,
    SOUND_CRY1ST_DARKELF_DIE,
};

constexpr StandardMonsterSoundSet kDeathSpiritSounds = {
    SOUND_CRY1ST_DEATHSPIRIT_MOVE1,
    SOUND_CRY1ST_DEATHSPIRIT_ATTACK1,
    SOUND_CRY1ST_DEATHSPIRIT_ATTACK2,
    SOUND_CRY1ST_DEATHSPIRIT_DIE,
};

constexpr StandardMonsterSoundSet kBalramSounds = {
    SOUND_CRY1ST_BALRAM_MOVE1,
    SOUND_CRY1ST_BALRAM_ATTACK1,
    SOUND_CRY1ST_BALRAM_ATTACK2,
    SOUND_CRY1ST_BALRAM_DIE,
};

constexpr StandardMonsterSoundSet kSoramSounds = {
    SOUND_CRY1ST_SORAM_MOVE1,
    SOUND_CRY1ST_SORAM_ATTACK1,
    SOUND_CRY1ST_SORAM_ATTACK2,
    SOUND_CRY1ST_SORAM_DIE,
};

constexpr StandardMonsterSoundSet kWerewolfSounds = {
    SOUND_CRY1ST_WWOLF_MOVE1,
    SOUND_CRY1ST_WWOLF_ATTACK1,
    SOUND_CRY1ST_WWOLF_ATTACK2,
    SOUND_CRY1ST_WWOLF_DIE,
};

constexpr StandardMonsterSoundSet kSolamSounds = {
    SOUND_CRY1ST_SCOUT2_MOVE1,
    SOUND_CRY1ST_SCOUT2_ATTACK1,
    SOUND_CRY1ST_SCOUT2_ATTACK2,
    SOUND_CRY1ST_SCOUT2_DIE,
};

constexpr StandardMonsterSoundSet kValamSounds = {
    SOUND_CRY1ST_SCOUT3_MOVE1,
    SOUND_CRY1ST_SCOUT3_ATTACK1,
    SOUND_CRY1ST_SCOUT3_ATTACK2,
    SOUND_CRY1ST_SCOUT3_DIE,
};

constexpr StandardMonsterSoundSet kScoutSounds = {
    SOUND_CRY1ST_SCOUT1_MOVE1,
    SOUND_CRY1ST_SCOUT1_ATTACK1,
    SOUND_CRY1ST_SCOUT1_ATTACK2,
    SOUND_CRY1ST_SCOUT1_DIE,
};

void PlayOneShotActionSound(OBJECT* object, ESound sound)
{
    if (object->SubType == FALSE)
    {
        object->SubType = TRUE;
        PlayBuffer(sound);
    }
}

void UpdateStandardMonsterSounds(OBJECT* object, const StandardMonsterSoundSet& sounds)
{
    if (object->CurrentAction == MONSTER01_WALK || object->CurrentAction == MONSTER01_RUN)
    {
        if (rand_fps_check(15))
        {
            PlayBuffer(static_cast<ESound>(sounds.moveBase + rand() % 2));
        }
    }
    else if (object->CurrentAction == MONSTER01_ATTACK1)
    {
        PlayOneShotActionSound(object, sounds.attack1);
    }
    else if (object->CurrentAction == MONSTER01_ATTACK2)
    {
        PlayOneShotActionSound(object, sounds.attack2);
    }
    else if (object->CurrentAction == MONSTER01_DIE)
    {
        PlayOneShotActionSound(object, sounds.die);
    }

    if (object->CurrentAction == MONSTER01_STOP1 || object->CurrentAction == MONSTER01_STOP2)
    {
        object->SubType = FALSE;
    }
}

void UpdateBossMonsterSounds(OBJECT* object, const BossMonsterSoundSet& sounds)
{
    if (object->CurrentAction == MONSTER01_WALK || object->CurrentAction == MONSTER01_RUN)
    {
        if (rand_fps_check(15))
        {
            PlayBuffer(static_cast<ESound>(sounds.moveBase + rand() % 2));
        }
    }
    else if (object->CurrentAction == MONSTER01_ATTACK1)
    {
        PlayOneShotActionSound(object, sounds.attack1);
    }
    else if (object->CurrentAction == MONSTER01_ATTACK2)
    {
        PlayOneShotActionSound(object, sounds.attack2);
    }
    else if (object->CurrentAction == MONSTER01_ATTACK3)
    {
        PlayOneShotActionSound(object, sounds.skill1);
    }
    else if (object->CurrentAction == MONSTER01_ATTACK4)
    {
        PlayOneShotActionSound(object, sounds.skill2);
    }
    else if (object->CurrentAction == MONSTER01_DIE)
    {
        PlayOneShotActionSound(object, sounds.die);
    }

    if (object->CurrentAction == MONSTER01_STOP1 || object->CurrentAction == MONSTER01_STOP2)
    {
        object->SubType = FALSE;
    }
}

void UpdateBallistaSounds(OBJECT* object)
{
    if (object->CurrentAction == MONSTER01_ATTACK1 || object->CurrentAction == MONSTER01_ATTACK2)
    {
        PlayOneShotActionSound(object, SOUND_CRY1ST_TANKER_ATTACK1);
    }
    else if (object->CurrentAction == MONSTER01_DIE)
    {
        PlayOneShotActionSound(object, SOUND_CRY1ST_TANKER_DIE);
    }

    if (!(object->CurrentAction == MONSTER01_ATTACK1 || object->CurrentAction == MONSTER01_DIE))
    {
        object->SubType = FALSE;
    }
}

void RenderDeathSpiritSprites(OBJECT* object)
{
    vec3_t      position;
    vec3_t      light;
    const int   dummy = rand() % 14;
    const float data  = (float)((float)dummy / (float)100);
    const float rot   = (float)(rand() % 360);

    Vector(1.0f, 1.0f, 1.0f, light);
    BoneManager::GetBonePosition(object, L"Monster94_zx", position);
    CreateSprite(BITMAP_DS_EFFECT, position, 1.5f, light, object);
    Vector(0.3f, 0.3f, 0.7f, light);
    CreateSprite(BITMAP_LIGHT, position, 3.5f + (data * 5), light, object);
    CreateSprite(BITMAP_LIGHT, position, 3.5f + (data * 5), light, object);
    CreateSprite(BITMAP_LIGHT, position, 3.5f + (data * 5), light, object);
    CreateSprite(BITMAP_DS_SHOCK, position, 0.8f + data, light, object, rot);

    BoneManager::GetBonePosition(object, L"Monster94_zx01", position);
    Vector(0.1f, 0.0f, 0.6f, light);
    CreateSprite(BITMAP_SHINY + 1, position, 0.8f, light, object, rot);
    if (rand_fps_check(2))
    {
        Vector(0.7f, 0.7f, 1.0f, light);
        CreateSprite(BITMAP_SHINY + 1, position, 0.8f, light, object, 360.f - rot);
    }
    Vector(0.3f, 0.3f, 0.7f, light);
    CreateSprite(BITMAP_LIGHT, position, 1.5f, light, object);
}

void RenderWerewolfHeroEffects(OBJECT* object)
{
    vec3_t position;
    vec3_t light;
    if (object->CurrentAction != MONSTER01_DIE)
    {
        Vector(0.9f, 0.2f, 0.1f, light);
        BoneManager::GetBonePosition(object, L"Monster95_Head", position);
        CreateSprite(BITMAP_LIGHT, position, 3.5f, light, object);
    }

    Vector(0.9f, 0.2f, 0.1f, light);
    if ((object->CurrentAction == MONSTER01_WALK || object->CurrentAction == MONSTER01_RUN) && rand_fps_check(10))
    {
        CreateParticle(BITMAP_SMOKE + 1, object->Position, object->Angle, light);
    }
}

void RenderSolamAttackEffect(OBJECT* object)
{
    if (object->CurrentAction != MONSTER01_ATTACK2
        || object->AnimationFrame < 4.0f || object->AnimationFrame > 6.0f)
    {
        return;
    }

    vec3_t position;
    vec3_t light;
    float  rotationMatrix[3][4];
    AngleMatrix(object->Angle, rotationMatrix);
    VectorRotate(object->Direction, rotationMatrix, position);
    Vector(1.f, 0.0f, 0.5f, light);
    CreateEffect(MODEL_PIERCING2, object->Position, object->Angle, light, 1);
}

void RenderValamBowSprites(OBJECT* object)
{
    vec3_t      position;
    vec3_t      light;
    const float rotation   = (float)(rand() % 360);
    const float luminosity = sinf(WorldTime * 0.0012f) * 0.8f + 1.3f;

    float scalePercent = 1.f;
    if (object->CurrentAction == MONSTER01_ATTACK1 || object->CurrentAction == MONSTER01_ATTACK2)
    {
        scalePercent = 0.5f;
    }

    BoneManager::GetBonePosition(object, L"Monster96_Center", position);
    Vector(luminosity * 0.f, luminosity * 0.5f, luminosity * 0.1f, light);
    CreateSprite(BITMAP_LIGHT, position, scalePercent, light, object);

    Vector(0.5f, 0.5f, 0.5f, light);
    const float shinyScale = 0.5f * scalePercent;

    BoneManager::GetBonePosition(object, L"Monster96_Top", position);
    CreateSprite(BITMAP_SHINY + 1, position, shinyScale, light, object, rotation);
    CreateSprite(BITMAP_SHINY + 1, position, shinyScale, light, object, 360.f - rotation);

    BoneManager::GetBonePosition(object, L"Monster96_Bottom", position);
    CreateSprite(BITMAP_SHINY + 1, position, shinyScale, light, object, rotation);
    CreateSprite(BITMAP_SHINY + 1, position, shinyScale, light, object, 360.f - rotation);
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
        case MODEL_CRYWOLF_ALTAR5:
            RenderCrywolfAltarVisual(o);
            return false;

        case MODEL_BALGASS:
            UpdateBossMonsterSounds(o, kBalgassSounds);
            return false;

        case MODEL_DARK_ELF_1:
            UpdateBossMonsterSounds(o, kDarkElfSounds);
            return false;

        case MODEL_BALLISTA:
            UpdateBallistaSounds(o);
            return false;

        case MODEL_DEATH_SPIRIT:
            UpdateStandardMonsterSounds(o, kDeathSpiritSounds);
            RenderDeathSpiritSprites(o);
            return true;

        case MODEL_BALRAM:
            UpdateStandardMonsterSounds(o, kBalramSounds);
            return true;

        case MODEL_SORAM:
            UpdateStandardMonsterSounds(o, kSoramSounds);
            return true;

        case MODEL_WEREWOLF_HERO:
            RenderWerewolfHeroEffects(o);
            UpdateStandardMonsterSounds(o, kWerewolfSounds);
            return true;

        case MODEL_SOLAM:
            RenderSolamAttackEffect(o);
            UpdateStandardMonsterSounds(o, kSolamSounds);
            return true;

        case MODEL_VALAM:
            RenderValamBowSprites(o);
            UpdateStandardMonsterSounds(o, kValamSounds);
            return true;

        case MODEL_SCOUT:
            UpdateStandardMonsterSounds(o, kScoutSounds);
            return true;
    }
    return false;
}
