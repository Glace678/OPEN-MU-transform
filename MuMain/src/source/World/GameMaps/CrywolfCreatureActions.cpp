// Purpose: Crywolf creature creation, motion, and attacks.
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

CHARACTER* M34CryWolf1st::CreateCryWolf1stMonster(int iType, int PosX, int PosY, int Key)
{
    if (!IsCyrWolf1st() && !(gMapManager.InDevilSquare()))
        return NULL;

    CHARACTER* c = NULL;

    switch (iType)
    {
        case MONSTER_HAMMER_SCOUT: {
            OpenMonsterModel(MONSTER_MODEL_SCOUT);
            c = CreateCharacter(Key, MODEL_SCOUT, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.2f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
        }
        break;
        case MONSTER_LANCE_SCOUT: {
            OpenMonsterModel(MONSTER_MODEL_SOLAM);
            c = CreateCharacter(Key, MODEL_SOLAM, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.2f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
        }
        break;
        case MONSTER_BOW_SCOUT: {
            OpenMonsterModel(MONSTER_MODEL_VALAM);
            c = CreateCharacter(Key, MODEL_VALAM, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.2f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;

            BoneManager::RegisterBone(c, L"Monster96_Top", 27);
            BoneManager::RegisterBone(c, L"Monster96_Center", 28);
            BoneManager::RegisterBone(c, L"Monster96_Bottom", 29);
        }
        break;
        case MONSTER_WEREWOLF: {
            OpenMonsterModel(MONSTER_MODEL_WEREWOLF_HERO);
            c = CreateCharacter(Key, MODEL_WEREWOLF_HERO, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.25f;
            c->Object.SubType = 0;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;

            BoneManager::RegisterBone(c, L"Monster95_Head", 6);
        }
        break;
        case MONSTER_SCOUTHERO: {
            OpenMonsterModel(MONSTER_MODEL_SCOUT);
            c = CreateCharacter(Key, MODEL_SCOUT, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.6f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
        }
        break;
        case MONSTER_WEREWOLFHERO: {
            OpenMonsterModel(MONSTER_MODEL_WEREWOLF_HERO);
            c = CreateCharacter(Key, MODEL_WEREWOLF_HERO, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.65f;
            c->Object.SubType = 1;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;

            BoneManager::RegisterBone(c, L"Monster95_Head", 6);
        }
        break;
        case MONSTER_VALAM:
        case MONSTER_BALRAM: {
            OpenMonsterModel(MONSTER_MODEL_BALRAM);
            c = CreateCharacter(Key, MODEL_BALRAM, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.25f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
        }
        break;
        case MONSTER_SOLAM:
        case MONSTER_SORAM: {
            OpenMonsterModel(MONSTER_MODEL_SORAM);
            c = CreateCharacter(Key, MODEL_SORAM, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.3f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
        }
        break;
        case MONSTER_BALGASS: {
            OpenMonsterModel(MONSTER_MODEL_BALGASS);
            c = CreateCharacter(Key, MODEL_BALGASS, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 2.f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 2, &c->Object,
                        30.f);
            CreateJoint(BITMAP_JOINT_ENERGY, c->Object.Position, c->Object.Position, c->Object.Angle, 3, &c->Object,
                        30.f);
        }
        break;
        case MONSTER_DEATH_SPIRIT: {
            OpenMonsterModel(MONSTER_MODEL_DEATH_SPIRIT);
            c = CreateCharacter(Key, MODEL_DEATH_SPIRIT, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.25f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;

            BoneManager::RegisterBone(c, L"Monster94_zx", 27);
            BoneManager::RegisterBone(c, L"Monster94_zx01", 28);
        }
        break;
        case MONSTER_DARK_ELF:
        case MONSTER_DARKELF: {
            OpenMonsterModel(MONSTER_MODEL_DARK_ELF_1);
            c = CreateCharacter(Key, MODEL_DARK_ELF_1, PosX, PosY);
            if (!c)
                break;
            c->Object.Scale   = 1.5f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;
            BoneManager::RegisterBone(c, L"Left_Hand", 17);
        }
        break;
        case MONSTER_BALLISTA: {
            OpenMonsterModel(MONSTER_MODEL_BALLISTA);
            c = CreateCharacter(Key, MODEL_BALLISTA, PosX, PosY, 180);
            if (!c)
                break;
            c->Object.Scale   = 1.0f;
            c->Weapon[0].Type = -1;
            c->Weapon[1].Type = -1;

            if (PosY == 90)
            {
            }
            if (PosX == 62)
                c->Object.Angle[2] = 90.0f;
            if (PosX == 183)
                c->Object.Angle[2] = 90.0f;
        }
        break;
    }

    return c;
}

bool M34CryWolf1st::MoveCryWolf1stMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_SCOUT: {
            float fActionSpeed    = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
            float fAnimationFrame = o->AnimationFrame - fActionSpeed;
            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                         o->HeadAngle);
            vec3_t Light;
            Vector(1.f, 1.f, 1.f, Light);
            if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                vec3_t EndPos, EndPos1, EndRelative;
                if (o->AnimationFrame >= 5.5f && o->AnimationFrame < (5.5f + fActionSpeed))
                {
                    Vector(0.f, 0.f, 0.f, EndRelative);
                    b->TransformPosition(BoneTransform[24], EndRelative, EndPos, false);
                    b->TransformPosition(BoneTransform[16], EndRelative, EndPos1, false);
                    Vector(1.f, 1.f, 1.f, Light);

                    for (int iu = 0; iu < 6; iu++)
                    {
                        CreateEffectFpsChecked(MODEL_STONE2, EndPos, o->Angle, o->Light);
                        CreateEffectFpsChecked(MODEL_STONE2, EndPos1, o->Angle, o->Light);
                    }
                }
            }
            else if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(10))
                {
                    CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, Light);
                }
            }
        }
        break;
        case MODEL_SORAM: {
            float  fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
            vec3_t Light;
            vec3_t EndPos, EndRelative;
            Vector(1.f, 1.f, 1.f, Light);

            if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->AnimationFrame >= 6.5f && o->AnimationFrame < (6.5f + fActionSpeed) && rand_fps_check(1))
                {
                    Vector(0.0f, 0.0f, 0.0f, EndRelative);
                    b->TransformPosition(o->BoneTransform[27], EndRelative, EndPos, true);
                    CreateEffect(BITMAP_CRATER, EndPos, o->Angle, o->Light, 2);
                    CreateParticle(BITMAP_BLUE_BLUR, EndPos, o->Angle, Light, 1);
                    CreateParticle(BITMAP_BLUE_BLUR, EndPos, o->Angle, Light, 1);
                    Vector(1.0f, 0.6f, 0.4f, Light);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);

                    for (int iu = 0; iu < 4; iu++)
                    {
                        CreateEffect(MODEL_BIG_STONE1, EndPos, o->Angle, o->Light, 10);
                        CreateEffect(MODEL_STONE2, EndPos, o->Angle, o->Light);
                    }
                }
            }
            else if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(10))
                {
                    CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, Light);
                }
            }
        }
        break;
        case MODEL_BALGASS: {
            MoveEye(o, b, 9, 10);
            float fActionSpeed    = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
            float fAnimationFrame = o->AnimationFrame - fActionSpeed;
            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                         o->HeadAngle);
            vec3_t Light;

            if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                vec3_t EndPos, EndRelative;
                if (o->AnimationFrame >= 7.5f && o->AnimationFrame < (7.5f + fActionSpeed) && rand_fps_check(1))
                {
                    Vector(0.f, 0.f, 0.f, EndRelative);
                    b->TransformPosition(BoneTransform[33], EndRelative, EndPos, false);
                    Vector(1.f, 1.f, 1.f, Light);
                    CreateEffect(BITMAP_CRATER, EndPos, o->Angle, o->Light, 2);
                    CreateParticle(BITMAP_EXPLOTION, EndPos, o->Angle, Light, 2);
                    for (int iu = 0; iu < 6; iu++)
                        CreateEffect(MODEL_BIG_STONE1, EndPos, o->Angle, o->Light, 10);
                    //						CreateEffect ( MODEL_STONE2,EndPos,o->Angle,o->Light);
                }
            }
            else if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(10))
                {
                    CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, Light);
                }
            }
        }
        break;
        case MODEL_BALRAM: {
            vec3_t Light;
            Vector(0.9f, 0.2f, 0.1f, Light);
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(10))
                {
                    CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, Light);
                }
            }
        }
        break;
        case MODEL_DARK_ELF_1: {
            if (m_CrywolfState == CRYWOLF_STATE_START && Dark_Elf_Check)
            {
                Dark_Elf_Check = false;

                vec3_t Light;
                vec3_t EndPos, EndRelative;

                Vector(1.f, 0.2f, 0.2f, Light);
                Vector(0.0f, 0.0f, 0.0f, EndRelative);
                b->TransformPosition(o->BoneTransform[27], EndRelative, EndPos, true);
                CreateEffect(BITMAP_CRATER, EndPos, o->Angle, o->Light, 2);
                CreateParticle(BITMAP_BLUE_BLUR, EndPos, o->Angle, Light, 1);
                CreateParticle(BITMAP_BLUE_BLUR, EndPos, o->Angle, Light, 1);
                Vector(1.0f, 0.2f, 0.2f, Light);
                CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
            }
        }
        break;
        case MODEL_DEATH_SPIRIT: {
            vec3_t Light;
            Vector(0.9f, 0.2f, 0.1f, Light);
            if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
            {
                if (rand_fps_check(10))
                {
                    CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, Light);
                }
            }
        }
        break;
        case MODEL_WEREWOLF_HERO: {
            //CreateEffect ( MODEL_SKILL_FURY_STRIKE, o->Position, o->Angle, o->Light, 1, o, -1, 0, 1 );
            vec3_t Position, Light;

            if (o->CurrentAction != MONSTER01_DIE)
            {
                Vector(0.9f, 0.2f, 0.1f, Light);
                BoneManager::GetBonePosition(o, L"Monster95_Head", Position);
                CreateSprite(BITMAP_LIGHT, Position, 3.5f, Light, o);
            }

            float  fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
            vec3_t EndPos, EndRelative;
            Vector(1.f, 1.f, 1.f, Light);

            //			CreateParticle(BITMAP_FIRE,EndPos,o->Angle,Light);
            if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                if (o->AnimationFrame >= 2.5f && o->AnimationFrame < (2.5f + fActionSpeed) && rand_fps_check(1))
                {
                    Vector(0.0f, 0.0f, 100.0f, EndRelative);
                    b->TransformPosition(o->BoneTransform[20], EndRelative, EndPos, true);
                    if (o->Scale > 1.25f)
                    {
                        //						Vector ( 0.f, 0.f, 1.f, Light );
                        CreateEffect(MODEL_SKILL_FURY_STRIKE, EndPos, o->Angle, Light, 1, o, -1, 0, 1);
                    }
                }
            }
            else
                //			Vector ( 0.9f, 0.2f, 0.1f, Light );
                //. Walking & Running Scene Processing
                if (o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
                {
                    if (rand_fps_check(10))
                    {
                        CreateParticle(BITMAP_SMOKE + 1, o->Position, o->Angle, Light);
                    }
                }
        }
        break;
        case MODEL_SOLAM: {
            vec3_t Position, Light;

            if (o->CurrentAction == MONSTER01_ATTACK2 && o->AnimationFrame >= 4.0f && o->AnimationFrame <= 6.0f)
            {
                float Matrix[3][4];
                AngleMatrix(o->Angle, Matrix);
                VectorRotate(o->Direction, Matrix, Position);

                Vector(1.f, 0.0f, 0.5f, Light);
                CreateEffectFpsChecked(MODEL_PIERCING2, o->Position, o->Angle, Light, 1);
            }
        }
        break;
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
        }
        break;
        case MODEL_BALLISTA: {
            if (m_CrywolfState == CRYWOLF_STATE_START)
            {
                if (rand_fps_check(100))
                {
                    SetAction(o, MONSTER01_ATTACK1);
                    o->Timer = 1;
                }

                if (o->CurrentAction == MONSTER01_ATTACK1 && o->Timer == 1 && o->AnimationFrame >= 5.0f)
                {
                    CreateEffect(MODEL_ARROW_TANKER, o->Position, o->Angle, o->Light, 1, o, o->PKKey);
                    o->Timer = 0;
                    return true;
                }
            }
        }
        break;
    }
    return false;
}

bool M34CryWolf1st::AttackEffectCryWolf1stMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    //CreateJoint ( BITMAP_FLARE+1, o->Position, o->Position, o->Angle, 6, o, 20.f, 40 );
    OBJECT* to = NULL;
    /*
        if ( c->TargetCharacter >= 0 && c->TargetCharacter<MAX_CHARACTERS_CLIENT )
        {
             tc = &CharactersClient[c->TargetCharacter];
             to = &tc->Object;
             o->Angle[2] = CreateAngle2D(o->Position, to->Position);
        }
    */
    if (!IsCyrWolf1st() && !(gMapManager.InDevilSquare()))
        return false;

    switch (o->Type)
    {
        case MODEL_VALAM: {
            if (c->CheckAttackTime(14))
            {
                CreateEffect(MODEL_ARROW_NATURE, o->Position, o->Angle, o->Light, 1, o, o->PKKey);
                c->SetLastAttackEffectTime();
                return true;
            }
        }
        break;
        case MODEL_BALRAM: {
            if (c->CheckAttackTime(14))
            {
                CreateEffect(MODEL_ARROW_HOLY, o->Position, o->Angle, o->Light, 1, o, o->PKKey);
                c->SetLastAttackEffectTime();
                return true;
            }
        }
        break;
        case MODEL_TANTALLOS: {
            vec3_t Angle;
            if (c->CheckAttackTime(1))
            {
                CreateInferno(o->Position);
                c->SetLastAttackEffectTime();
            }
            if (c->CheckAttackTime(14))
            {
                if (c->MonsterIndex == MONSTER_ZAIKAN)
                {
                    if ((c->Skill) == AT_SKILL_BOSS)
                    {
                        for (int i = 0; i < 18; i++)
                        {
                            VectorCopy(o->Angle, Angle);
                            Angle[2] += i * 20.f;
                            CreateEffect(MODEL_STAFF_OF_DESTRUCTION, o->Position, Angle, o->Light);
                        }
                    }
                }

                c->SetLastAttackEffectTime();
            }
        }
        break;
        case MODEL_BEAM_KNIGHT: {
            vec3_t p, Position, Angle;
            Vector(0.f, 0.f, 0.f, p);
            for (int i = 0; i < 6; i++)
            {
                int Hand = 0;
                if (i >= 3)
                    Hand = 1;
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
                Vector(0.f, 0.f, (float)(rand() % 360), Angle);

                if (to != NULL)
                {
                    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 50.f);
                    CreateJointFpsChecked(BITMAP_JOINT_THUNDER, Position, to->Position, Angle, 2, to, 10.f);
                }
            }
            if (c->CheckAttackTime(1))
            {
                PlayBuffer(SOUND_EVIL);
                c->SetLastAttackEffectTime();
            }

            for (int i = 0; i < 4; i++)
            {
                int Hand = 0;
                if (i >= 2)
                    Hand = 1;
                b->TransformPosition(o->BoneTransform[c->Weapon[Hand].LinkBone], p, Position, true);
                Vector(0.f, 0.f, (float)(rand() % 360), Angle);
                if (to != NULL)
                    CreateJointFpsChecked(BITMAP_JOINT_LASER + 1, Position, to->Position, Angle, 0, to, 50.f);
                CreateParticleFpsChecked(BITMAP_FIRE, Position, o->Angle, o->Light);
            }
        }
        break;
        case MODEL_BALLISTA: {
            if (c->CheckAttackTime(15))
            {
                CreateEffect(MODEL_ARROW_TANKER, o->Position, o->Angle, o->Light, 1, o, o->PKKey);
                c->SetLastAttackEffectTime();
                return true;
            }
        }
        break;
    }
    return false;
}

bool M34CryWolf1st::SetCurrentActionCrywolfMonster(CHARACTER* c, OBJECT* o)
{
    if (!IsCyrWolf1st() && !(gMapManager.InDevilSquare()))
        return false;

    switch (c->MonsterIndex)
    {
        case MONSTER_DARK_ELF:
        case MONSTER_DARKELF:
        case MONSTER_BALRAM:
        case MONSTER_DEATH_SPIRIT:
        case MONSTER_SORAM:
        case MONSTER_BALGASS:
            return CheckMonsterSkill(c, o);
    }
    return false;
}
