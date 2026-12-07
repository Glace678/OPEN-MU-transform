// Purpose: Kanturu outskirts combat updates and weapon trails.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Kanturu map hooks and encounter state.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "UI/Legacy/UIWindows.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Effects/ZzzEffect.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "World/MapInfra/MapManager.h"
#include "Render/Models/BoneManager.h"
#include "Audio/DSPlaySound.h"

using namespace M37Kanturu1st;

bool M37Kanturu1st::AttackEffectKanturu1stMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (!IsKanturu1st())
        return false;

    switch (o->Type)
    {
        case MODEL_BERSERK: {
            return true;
        }
        break;
        case MODEL_GIGANTIS: {
            return true;
        }
        break;
        case MODEL_GENOCIDER: {
            return true;
        }
        break;
        case MODEL_SPLINTER_WOLF: {
            return true;
        }
        break;
        case MODEL_IRON_RIDER: {
            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                vec3_t vPos, vRelative;
                vec3_t vLight = {0.8f, 1.0f, 0.8f};
                Vector(0.f, 0.f, 0.f, vRelative);
                vRelative[0] = (float)(4 - rand() % 5);
                vRelative[1] = (float)(4 - rand() % 5);
                vRelative[2] = (float)(4 - rand() % 5);
                BoneManager::GetBonePosition(o, L"IRON_RIDER_BOW_6", vRelative, vPos);
                CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 10, 4.0f);
            }

            if (c->CheckAttackTime(10))
            {
                vec3_t vPos, vRelative;
                Vector(0.f, 0.f, 0.f, vRelative);
                BoneManager::GetBonePosition(o, L"IRON_RIDER_BOW_6", vRelative, vPos);
                CreateEffect(MODEL_IRON_RIDER_ARROW, vPos, o->Angle, o->Light, 0);
                c->SetLastAttackEffectTime();
            }

            return true;
        }
        break;
        case MODEL_BLADE_HUNTER: {
            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (c->CheckAttackTime(14))
                //				if(o->AnimationFrame >= StartAction && o->AnimationFrame < (StartAction + fActionSpeed))
                {
                    vec3_t vPos, vRelative, Light;
                    Vector(140.f, 0.f, -30.f, vRelative);
                    Vector(0.2f, 0.2f, 1.f, Light);
                    BoneManager::GetBonePosition(o, L"BLADE_L_HAND", vRelative, vPos);

                    CreateEffect(MODEL_BLADE_SKILL, vPos, o->Angle, Light, 0);

                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.3f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 2.3f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.8f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.3f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 2.3f);
                    CreateParticle(BITMAP_EXPLOTION + 1, vPos, o->Angle, o->Light, 0, 1.8f);
                    c->SetLastAttackEffectTime();
                }
            }

            return true;
        }
        break;
        case MODEL_KENTAUROS: {
            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                vec3_t vLight = {0.3f, 0.5f, 0.7f};
                vec3_t vPos, vRelative;
                Vector(0.f, 0.f, 0.f, vRelative);
                int   index = 31;
                float Width = 2.f;
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_23", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_24", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_25", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_26", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_18", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_19", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_20", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_21", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
            }
            if (c->CheckAttackTime(14))
            {
                vec3_t vPos, vRelative;

                if (o->CurrentAction == MONSTER01_ATTACK1)
                {
                    Vector(30.f, -30.f, 0.f, vRelative);
                    BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_25", vRelative, vPos);
                    CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
                }
                else
                {
                    Vector(60.f, -30.f, 50.f, vRelative);
                    BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_23", vRelative, vPos);
                    CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
                    o->Angle[2] += 15.f;
                    CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
                    o->Angle[2] -= 30.f;
                    CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
                    o->Angle[2] += 15.f;
                }

                c->SetLastAttackEffectTime();
            }

            return true;
        }
        break;
        case MODEL_BERSERKER_WARRIOR: {
            return true;
        }
        break;
        case MODEL_KENTAUROS_WARRIOR: {
            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                vec3_t vLight = {0.3f, 0.5f, 0.7f};
                vec3_t vPos, vRelative;
                Vector(0.f, 0.f, 0.f, vRelative);
                int   index = 31;
                float Width = 2.f;
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_23", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_24", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_25", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_26", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_18", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_19", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_20", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
                BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_21", vRelative, vPos);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, index, Width);
            }
            if (c->CheckAttackTime(14))
            {
                vec3_t vPos, vRelative;

                if (o->CurrentAction == MONSTER01_ATTACK1)
                {
                    Vector(30.f, -30.f, 0.f, vRelative);
                    BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_25", vRelative, vPos);
                    CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
                }
                else
                {
                    Vector(60.f, -30.f, 50.f, vRelative);
                    BoneManager::GetBonePosition(o, L"KENTAUROS_BIP_23", vRelative, vPos);
                    CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
                    o->Angle[2] += 15.f;
                    CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
                    o->Angle[2] -= 30.f;
                    CreateEffect(MODEL_KENTAUROS_ARROW, vPos, o->Angle, o->Light, 0);
                    o->Angle[2] += 15.f;
                }

                c->SetLastAttackEffectTime();
            }

            return true;
        }
        break;
        case MODEL_GIGANTIS_WARRIOR: {
            return true;
        }
        break;
        case MODEL_SOCCERBALL: {
            return true;
        }
        break;
    }

    return false;
}

bool M37Kanturu1st::MoveKanturu1stMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_BERSERK:
            break;
        case MODEL_GIGANTIS:
            break;
        case MODEL_GENOCIDER:
            break;
        case MODEL_KENTAUROS:
            break;
        case MODEL_BERSERKER_WARRIOR: {
        }
        break;
        case MODEL_KENTAUROS_WARRIOR: {
        }
        break;
        case MODEL_GIGANTIS_WARRIOR: {
        }
        break;
        case MODEL_SOCCERBALL: {
        }
        break;
    }

    return false;
}

void M37Kanturu1st::MoveKanturu1stBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    switch (o->Type)
    {
        case MODEL_SATYROS: {
            if ((o->AnimationFrame >= 3.6f && o->AnimationFrame <= 6.0f && o->CurrentAction == MONSTER01_ATTACK1) ||
                (o->AnimationFrame >= 3.6f && o->AnimationFrame <= 6.0f && o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(0.3f, 1.0f, 3.5f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, 0.f, StartRelative);
                    Vector(0.f, 0.f, -200.f, EndRelative);

                    b->TransformPosition(BoneTransform[44], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[44], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 1);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_BERSERK: {
            if ((o->AnimationFrame >= 3.5f && o->AnimationFrame <= 6.7f && o->CurrentAction == MONSTER01_ATTACK1) ||
                (o->AnimationFrame >= 3.5f && o->AnimationFrame <= 6.7f && o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(0.3f, 2.0f, 0.5f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(-20.f, 0.f, 0.f, StartRelative);
                    Vector(100.f, 0.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[33], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[34], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 1);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_BLADE_HUNTER: {
            float Start_Frame = 5.9f;
            float End_Frame   = 7.55f;
            if ((o->AnimationFrame >= Start_Frame && o->AnimationFrame <= End_Frame &&
                 o->CurrentAction == MONSTER01_ATTACK1) ||
                (o->AnimationFrame >= Start_Frame && o->AnimationFrame <= End_Frame &&
                 o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(1.0f, 1.2f, 2.f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, 0.f, StartRelative);
                    Vector(0.f, 0.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[55], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[54], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_GIGANTIS: {
            if ((o->AnimationFrame >= 3.5f && o->AnimationFrame <= 5.9f && o->CurrentAction == MONSTER01_ATTACK1) ||
                (o->AnimationFrame >= 3.5f && o->AnimationFrame <= 5.9f && o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(1.0f, 1.2f, 2.f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, 0.f, StartRelative);
                    Vector(0.f, 0.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[34], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[33], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_GENOCIDER: {
            if ((o->AnimationFrame >= 5.5f && o->AnimationFrame <= 6.9f && o->CurrentAction == MONSTER01_ATTACK1) ||
                (o->AnimationFrame >= 5.5f && o->AnimationFrame <= 6.9f && o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(1.0f, 0.2f, 0.0f, Light);

                //				vec3_t vPos, vRelative;
                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 18; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(-40.f, 0.f, 0.f, StartRelative);
                    Vector(10.f, 0.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[49], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[49], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0, true, 0);

                    b->TransformPosition(BoneTransform[51], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[51], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0, true, 1);

                    b->TransformPosition(BoneTransform[50], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[50], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0, true, 2);

                    b->TransformPosition(BoneTransform[52], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[52], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0, true, 3);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_BERSERKER_WARRIOR: {
            if ((o->AnimationFrame >= 3.5f && o->AnimationFrame <= 6.7f && o->CurrentAction == MONSTER01_ATTACK1) ||
                (o->AnimationFrame >= 3.5f && o->AnimationFrame <= 6.7f && o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(0.3f, 2.0f, 0.5f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(-20.f, 0.f, 0.f, StartRelative);
                    Vector(100.f, 0.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[33], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[34], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 1);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_KENTAUROS_WARRIOR: {
            if ((o->AnimationFrame >= 3.5f && o->AnimationFrame <= 5.9f && o->CurrentAction == MONSTER01_ATTACK1) ||
                (o->AnimationFrame >= 3.5f && o->AnimationFrame <= 5.9f && o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(1.0f, 1.2f, 2.f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, 0.f, StartRelative);
                    Vector(0.f, 0.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[34], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[33], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_GIGANTIS_WARRIOR: {
            if ((o->AnimationFrame >= 5.5f && o->AnimationFrame <= 6.9f && o->CurrentAction == MONSTER01_ATTACK1) ||
                (o->AnimationFrame >= 5.5f && o->AnimationFrame <= 6.9f && o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(1.0f, 0.2f, 0.0f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 18; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(-40.f, 0.f, 0.f, StartRelative);
                    Vector(10.f, 0.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[49], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[49], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0, true, 0);

                    b->TransformPosition(BoneTransform[51], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[51], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0, true, 1);

                    b->TransformPosition(BoneTransform[50], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[50], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0, true, 2);

                    b->TransformPosition(BoneTransform[52], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[52], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0, true, 3);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
    }
}
