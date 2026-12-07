// Purpose: Raklion monster effects and weapon trails.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Raklion map handler, monster models and the map clock.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Models/BoneManager.h"
#include "Render/Terrain/ZzzLodTerrain.h"

#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"

using namespace SEASON4A;

extern int g_iLimitAttackTime;
extern float IntensityTransform[MAX_MESH][MAX_VERTICES];

void CGM_Raklion::MoveBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    //int iType = MODEL_MONSTER01+455;

    switch (o->Type)
    {
        case MODEL_ICE_WALKER: {
        }
        break;
        case MODEL_GIANT_MAMMOTH: {
        }
        break;
        case MODEL_ICE_GIANT: {
            float Start_Frame = 3.f;
            float End_Frame   = 8.0f;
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

                    b->TransformPosition(BoneTransform[35], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[36], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_COOLUTIN: {
        }
        break;
        case MODEL_IRON_KNIGHT: {
            // RenderMonsterVisual()
        }
        break;

        case MODEL_SELUPAN: {
            // RenderMonsterVisual()
        }
        break;
        case MODEL_SPIDER_EGGS_1:
        case MODEL_SPIDER_EGGS_2:
        case MODEL_SPIDER_EGGS_3: {
        }
        break;

        case MODEL_DARK_MAMMOTH: {
        }
        break;
        case MODEL_DARK_GIANT: {
            float Start_Frame = 3.f;
            float End_Frame   = 8.0f;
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

                    b->TransformPosition(BoneTransform[35], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[36], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }  // case MODEL_MONSTER01+456:
        break;
        case MODEL_DARK_IRON_KNIGHT: {
        }
        break;
        case MODEL_DARK_COOLUTIN: {
        }
        break;
    }
}

bool CGM_Raklion::RenderMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    vec3_t vPos, vRelative, vLight;

    switch (o->Type)
    {
        case MODEL_ICE_WALKER: {
        }
        break;
        case MODEL_GIANT_MAMMOTH: {
        }
        break;
        case MODEL_ICE_GIANT:
            if (o->CurrentAction == MONSTER01_ATTACK2 && o->AnimationFrame > 7.4f && o->AnimationFrame < 7.7f)
            {
                CreateInferno(o->Position, 5);
            }
            else if (o->CurrentAction == MONSTER01_DIE && (int)o->LifeTime == 100)
            {
                const int nBonesCount         = 8;
                int       iBones[nBonesCount] = {4, 7, 10, 22, 39, 44, 12, 24};
                for (int i = 0; i < nBonesCount; ++i)
                {
                    Vector(0.3f, 0.6f, 1.0f, vLight);

                    b->TransformByObjectBone(vPos, o, iBones[i]);
                    for (int j = 0; j < 12; ++j)
                        CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, vPos, o->Angle, vLight, 0);
                }

                o->LifeTime        = 90;
                o->m_bRenderShadow = false;

                Vector(1.0f, 1.0f, 1.0f, vLight);

                b->TransformByObjectBone(vPos, o, 5);
                CreateEffect(MODEL_ICE_GIANT_PART1, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 3);
                CreateEffect(MODEL_ICE_GIANT_PART2, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 11);
                CreateEffect(MODEL_ICE_GIANT_PART3, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 23);
                CreateEffect(MODEL_ICE_GIANT_PART4, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 39);
                CreateEffect(MODEL_ICE_GIANT_PART5, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 45);
                CreateEffect(MODEL_ICE_GIANT_PART6, vPos, o->Angle, vLight, 0, o, 0, 0);
            }
            break;
        case MODEL_COOLUTIN: {
        }
        break;
        case MODEL_IRON_KNIGHT: {
            vec3_t Light;
            Vector(1.0f, 1.2f, 2.f, Light);

            vec3_t StartPos, StartRelative;
            vec3_t EndPos, EndRelative;

            float fActionSpeed    = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
            float fSpeedPerFrame  = fActionSpeed / 10.f;
            float fAnimationFrame = o->AnimationFrame - fActionSpeed;
            for (int i = 0; i < 10; i++)
            {
                b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                             o->HeadAngle);

                Vector(0.f, 0.f, 0.f, StartRelative);
                Vector(0.f, 0.f, 0.f, EndRelative);

                b->TransformPosition(BoneTransform[35], StartRelative, StartPos, false);
                b->TransformPosition(BoneTransform[36], EndRelative, EndPos, false);
                CreateBlur(c, StartPos, EndPos, Light, 3);

                fAnimationFrame += fSpeedPerFrame;
            }

            int iBones[] = {20, 37, 45, 51};

            for (int i = 0; i < 4; ++i)
            {
                if (rand() % 6 > 0)
                    continue;

                if (rand() % 3 > 0)
                {
                    Vector(0.3f, 0.6f, 1.0f, vLight);
                }
                else
                {
                    Vector(0.8f, 0.8f, 0.8f, vLight);
                }

                b->TransformByObjectBone(vPos, o, iBones[i]);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 50, 1.0f);
                CreateParticle(BITMAP_SMOKELINE1 + rand() % 3, vPos, o->Angle, vLight, 2, 0.8f);
            }

            if (o->CurrentAction == MONSTER01_ATTACK2)
            {

                // 			if ( 8 == c->AttackTime)
                // 			{
                // 				PlayBuffer(SOUND_SKILL_SWORD2);
                // 			}

                if (2 <= c->AttackTime && c->AttackTime <= 8 && rand_fps_check(1))
                {
                    for (int j = 0; j < 3; ++j)
                    {
                        vec3_t CurPos;
                        VectorCopy(o->Position, CurPos);
                        CurPos[2] += 120.0f;
                        vec3_t TempPos;
                        GetNearRandomPos(CurPos, 300, TempPos);
                        float fDistance = 1400.0f;
                        TempPos[0] += -fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
                        TempPos[1] += fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
                        CreateJoint(MODEL_SPEARSKILL, TempPos, TempPos, o->Angle, 2, o, 40.0f);
                    }
                }
                if (c->AttackTime <= 8 && rand_fps_check(1))
                {
                    vec3_t Position2 = {0.0f, 0.0f, 0.0f};
                    b->TransformPosition(o->BoneTransform[26], Position2, o->m_vPosSword, true);

                    float fDistance = 300.0f;
                    o->m_vPosSword[0] += fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
                    o->m_vPosSword[1] += -fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
                }
                if (6 <= c->AttackTime && c->AttackTime <= 12 && rand_fps_check(2))
                {
                    vec3_t Position;
                    vec3_t Position2 = {0.0f, 0.0f, 0.0f};

                    b->TransformPosition(o->BoneTransform[26], Position2, Position, true);

                    float fDistance = 100.0f + (float)(c->AttackTime - 8) * 10.0f;
                    Position[0] += fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
                    Position[1] += -fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
                    vec3_t Light = {1.0f, 1.0f, 1.0f};
                    CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 1, o);
                    // 				CreateEffect( MODEL_SPEAR, Position, o->Angle, Light, 1, o);

                    if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
                    {
                        CHARACTER* tc = &CharactersClient[c->TargetCharacter];
                        if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
                        {
                            OBJECT* to = &tc->Object;
                            if (10 <= c->AttackTime && to->Live)
                            {
                                to->m_byHurtByDeathstab = 35;
                            }
                        }
                    }
                }
                if (c->AttackTime >= 12)
                {
                    c->AttackTime = g_iLimitAttackTime;

                    CreateEffect(MODEL_COMBO, o->Position, o->Angle, o->Light);
                    //				PlayBuffer(SOUND_COMBO);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame < 1.0f && rand_fps_check(1))
            {
                int iBones[] = {20, 37, 45, 51};
                for (int i = 0; i < 4; ++i)
                {
                    Vector(0.3f, 0.5f, 1.0f, vLight);

                    b->TransformByObjectBone(vPos, o, iBones[i]);
                    for (int j = 0; j < 6; ++j)
                        CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, vPos, o->Angle, vLight, 0);
                }
            }
        }
        break;
        case MODEL_SELUPAN: {
            vec3_t Light;
            Vector(1.0f, 1.2f, 2.f, Light);

            vec3_t StartPos, StartRelative;
            vec3_t EndPos, EndRelative;

            float fActionSpeed    = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
            float fSpeedPerFrame  = fActionSpeed / 10.f;
            float fAnimationFrame = o->AnimationFrame - fActionSpeed;
            for (int i = 0; i < 10; i++)
            {
                b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                             o->HeadAngle);

                Vector(0.f, 0.f, 0.f, StartRelative);
                Vector(0.f, 0.f, 0.f, EndRelative);

                b->TransformPosition(BoneTransform[69], StartRelative, StartPos, false);
                b->TransformPosition(BoneTransform[73], EndRelative, EndPos, false);
                CreateBlur(c, StartPos, EndPos, Light, 0);

                fAnimationFrame += fSpeedPerFrame;
            }

            VectorCopy(o->Position, b->BodyOrigin);
            Vector(0.0f, 0.0f, 0.0f, vRelative);

            float fLumi1 = (sinf(WorldTime * 0.004f) + 1.f) * 0.25f;
            float fLumi2 = (sinf(WorldTime * 0.004f) + 1.f) * 0.2f;

            Vector(0.3f + fLumi1, 0.6f + fLumi1, 1.0f + fLumi1, vLight);
            Vector(0.0f, 10.0f, 0.0f, vRelative);
            b->TransformByObjectBone(vPos, o, 9, vRelative);
            // flare01.jpg
            CreateSprite(BITMAP_LIGHT, vPos, 2.0f + fLumi2, vLight, o);
            CreateSprite(BITMAP_LIGHT, vPos, 2.0f + fLumi2, vLight, o);
            CreateSprite(BITMAP_LIGHT, vPos, 3.0f + fLumi2, vLight, o);

            Vector(0.0f, 0.0f, 0.0f, vRelative);
            fLumi1 = (sinf(WorldTime * 0.004f) + 1.f) * 0.1f;
            Vector(0.1f + fLumi1, 0.2f + fLumi1, 1.0f + fLumi1, vLight);
            Vector(0.0f, 0.0f, 0.0f, vRelative);
            b->TransformByObjectBone(vPos, o, 70);
            // flare01.jpg
            CreateSprite(BITMAP_LIGHT, vPos, 2.1f + fLumi2, vLight, o, (int)WorldTime * 0.08f);
            // shiny05.jpg
            CreateSprite(BITMAP_SHINY + 6, vPos, 1.8f + fLumi2, vLight, o);

            Vector(0.0f, 0.0f, 0.0f, vRelative);
            b->TransformByObjectBone(vPos, o, 74);
            // flare01.jpg
            CreateSprite(BITMAP_LIGHT, vPos, 2.1f + fLumi2, vLight, o, (int)WorldTime * 0.08f);
            // shiny05.jpg
            CreateSprite(BITMAP_SHINY + 6, vPos, 1.8f + fLumi2, vLight, o);

            b->TransformByObjectBone(vPos, o, 71);
            // clouds2.jpg
            CreateSprite(BITMAP_EVENT_CLOUD, vPos, 0.6f, vLight, o, -(int)WorldTime * 0.1f);
            CreateSprite(BITMAP_EVENT_CLOUD, vPos, 0.40f, vLight, o, -(int)WorldTime * 0.2f);
            // flare01.jpg
            CreateSprite(BITMAP_LIGHT, vPos, 2.3f + fLumi2, vLight, o);
            // Shiny02.jpg
            CreateSprite(BITMAP_SHINY + 1, vPos, 2.3f + fLumi2, vLight, o, (int)WorldTime * 0.08f);
            // shiny05.jpg
            CreateSprite(BITMAP_SHINY + 6, vPos, 2.3f + fLumi2, vLight, o, (int)WorldTime * 0.15f);
            CreateParticle(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 11, 1.5f);

            b->TransformByObjectBone(vPos, o, 72);
            // flare01.jpg
            CreateSprite(BITMAP_LIGHT, vPos, 1.8f + fLumi2, vLight, o);
            // shiny05.jpg
            CreateSprite(BITMAP_SHINY + 6, vPos, 1.3f + fLumi2, vLight, o);

            return true;
        }
        break;
        case MODEL_SPIDER_EGGS_1:
        case MODEL_SPIDER_EGGS_2:
        case MODEL_SPIDER_EGGS_3: {
            return true;
        }
        break;
        case MODEL_DARK_MAMMOTH: {
        }
        break;
        case MODEL_DARK_GIANT: {
            if (o->CurrentAction == MONSTER01_ATTACK2 && o->AnimationFrame > 7.4f && o->AnimationFrame < 7.7f)
            {
                CreateInferno(o->Position, 5);
            }
            else if (o->CurrentAction == MONSTER01_DIE && (int)o->LifeTime == 100)
            {
                const int nBonesCount         = 8;
                int       iBones[nBonesCount] = {4, 7, 10, 22, 39, 44, 12, 24};
                for (int i = 0; i < nBonesCount; ++i)
                {
                    Vector(0.3f, 0.6f, 1.0f, vLight);

                    b->TransformByObjectBone(vPos, o, iBones[i]);
                    for (int j = 0; j < 12; ++j)
                        CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, vPos, o->Angle, vLight, 0);
                }

                o->LifeTime        = 90;
                o->m_bRenderShadow = false;

                Vector(1.0f, 1.0f, 1.0f, vLight);

                b->TransformByObjectBone(vPos, o, 5);
                CreateEffect(MODEL_ICE_GIANT_PART1, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 3);
                CreateEffect(MODEL_ICE_GIANT_PART2, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 11);
                CreateEffect(MODEL_ICE_GIANT_PART3, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 23);
                CreateEffect(MODEL_ICE_GIANT_PART4, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 39);
                CreateEffect(MODEL_ICE_GIANT_PART5, vPos, o->Angle, vLight, 0, o, 0, 0);
                b->TransformByObjectBone(vPos, o, 45);
                CreateEffect(MODEL_ICE_GIANT_PART6, vPos, o->Angle, vLight, 0, o, 0, 0);
            }
        }
        break;
        case MODEL_DARK_IRON_KNIGHT: {
            vec3_t Light;
            Vector(1.0f, 1.2f, 2.f, Light);

            vec3_t StartPos, StartRelative;
            vec3_t EndPos, EndRelative;

            float fActionSpeed    = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
            float fSpeedPerFrame  = fActionSpeed / 10.f;
            float fAnimationFrame = o->AnimationFrame - fActionSpeed;
            for (int i = 0; i < 10; i++)
            {
                b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                             o->HeadAngle);

                Vector(0.f, 0.f, 0.f, StartRelative);
                Vector(0.f, 0.f, 0.f, EndRelative);

                b->TransformPosition(BoneTransform[35], StartRelative, StartPos, false);
                b->TransformPosition(BoneTransform[36], EndRelative, EndPos, false);
                CreateBlur(c, StartPos, EndPos, Light, 3);

                fAnimationFrame += fSpeedPerFrame;
            }

            int iBones[] = {20, 37, 45, 51};

            for (int i = 0; i < 4; ++i)
            {
                if (rand() % 6 > 0)
                    continue;

                if (rand() % 3 > 0)
                {
                    Vector(0.3f, 0.6f, 1.0f, vLight);
                }
                else
                {
                    Vector(0.8f, 0.8f, 0.8f, vLight);
                }

                b->TransformByObjectBone(vPos, o, iBones[i]);
                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 50, 1.0f);
                CreateParticle(BITMAP_SMOKELINE1 + rand() % 3, vPos, o->Angle, vLight, 2, 0.8f);
            }

            if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                // 			if ( 8 == c->AttackTime)
                // 			{
                // 				PlayBuffer(SOUND_SKILL_SWORD2);
                // 			}

                if (2 <= c->AttackTime && c->AttackTime <= 8)
                {
                    for (int j = 0; j < 3; ++j)
                    {
                        vec3_t CurPos;
                        VectorCopy(o->Position, CurPos);
                        CurPos[2] += 120.0f;
                        vec3_t TempPos;
                        GetNearRandomPos(CurPos, 300, TempPos);
                        float fDistance = 1400.0f;
                        TempPos[0] += -fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
                        TempPos[1] += fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
                        CreateJoint(MODEL_SPEARSKILL, TempPos, TempPos, o->Angle, 2, o, 40.0f);
                    }
                }
                if (c->AttackTime <= 8)
                {
                    vec3_t Position2 = {0.0f, 0.0f, 0.0f};
                    b->TransformPosition(o->BoneTransform[26], Position2, o->m_vPosSword, true);

                    float fDistance = 300.0f;
                    o->m_vPosSword[0] += fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
                    o->m_vPosSword[1] += -fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
                }
                if (6 <= c->AttackTime && c->AttackTime <= 12 && rand_fps_check(2))
                {
                    vec3_t Position;
                    vec3_t Position2 = {0.0f, 0.0f, 0.0f};

                    b->TransformPosition(o->BoneTransform[26], Position2, Position, true);

                    float fDistance = 100.0f + (float)(c->AttackTime - 8) * 10.0f;
                    Position[0] += fDistance * sinf(o->Angle[2] * Q_PI / 180.0f);
                    Position[1] += -fDistance * cosf(o->Angle[2] * Q_PI / 180.0f);
                    vec3_t Light = {1.0f, 1.0f, 1.0f};
                    CreateEffect(MODEL_SPEAR, Position, o->Angle, Light, 1, o);
                    // 				CreateEffect( MODEL_SPEAR, Position, o->Angle, Light, 1, o);

                    if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
                    {
                        CHARACTER* tc = &CharactersClient[c->TargetCharacter];
                        if (c->TargetCharacter >= 0 && c->TargetCharacter < MAX_CHARACTERS_CLIENT)
                        {
                            OBJECT* to = &tc->Object;
                            if (10 <= c->AttackTime && to->Live)
                            {
                                to->m_byHurtByDeathstab = 35;
                            }
                        }
                    }
                }
                if (c->AttackTime >= 12)
                {
                    c->AttackTime = g_iLimitAttackTime;

                    CreateEffect(MODEL_COMBO, o->Position, o->Angle, o->Light);
                    //				PlayBuffer(SOUND_COMBO);
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame < 1.0f)
            {
                int iBones[] = {20, 37, 45, 51};
                for (int i = 0; i < 4; ++i)
                {
                    Vector(0.3f, 0.5f, 1.0f, vLight);

                    b->TransformByObjectBone(vPos, o, iBones[i]);
                    for (int j = 0; j < 6; ++j)
                        CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, vPos, o->Angle, vLight, 0);
                }
            }
        }
        break;
        case MODEL_DARK_COOLUTIN: {
        }
        break;
    }

    return true;
}
