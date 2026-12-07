// Purpose: First Empire Guardian monster trails and effects.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Empire Guardian map handlers and the active encounter.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Models/BoneManager.h"
#include "Engine/Physics/PhysicsManager.h"
#include "World/MapInfra/MapManager.h"
#include "Engine/AI/GOBoid.h"

void GMEmpireGuardian1::MoveBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    vec3_t Light;
    vec3_t StartPos, StartRelative;
    vec3_t EndPos, EndRelative;
    Vector(1.0f, 1.0f, 1.0f, Light);
    Vector(0.0f, 0.0f, 0.0f, StartRelative);
    Vector(0.0f, 0.0f, 0.0f, EndRelative);

    float fActionSpeed    = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
    float fSpeedPerFrame  = fActionSpeed / 10.f;
    float fAnimationFrame = o->AnimationFrame - fActionSpeed;

    switch (o->Type)
    {
        case MODEL_RAYMOND: {
            float Start_Frame = 0.0f;
            float End_Frame   = 0.0f;

            switch (o->CurrentAction)
            {
                case MONSTER01_STOP1:
                case MONSTER01_STOP2:
                case MONSTER01_WALK:
                case MONSTER01_DIE:
                    break;
                case MONSTER01_ATTACK1: {
                    Start_Frame = 4.0f;
                    End_Frame   = 11.0f;
                }
                break;
                case MONSTER01_ATTACK2:
                case MONSTER01_ATTACK3: {
                    Start_Frame = 5.0f;
                    End_Frame   = 10.0f;
                }
                break;
            }

            if ((o->AnimationFrame >= Start_Frame && o->AnimationFrame <= End_Frame) &&
                ((o->CurrentAction == MONSTER01_ATTACK1) || (o->CurrentAction == MONSTER01_ATTACK2) ||
                 (o->CurrentAction == MONSTER01_ATTACK3)))
            {
                BMD*   b = &Models[o->Type];
                vec3_t Light;

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fDelay = 5.0f;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / fDelay;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < fDelay; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, 0.f, StartRelative);
                    Vector(0.f, 0.f, 0.f, EndRelative);

                    Vector(0.9f, 0.2f, 0.1f, Light);
                    b->TransformPosition(BoneTransform[32], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[33], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_DEVIL_LORD: {
            switch (o->CurrentAction)
            {
                case MONSTER01_ATTACK1: {
                    if (4.0f <= o->AnimationFrame && o->AnimationFrame < 6.0f)
                    {
                        Vector(1.0f, 0.2f, 0.0f, Light);
                        Vector(0.0f, 0.0f, 0.0f, StartRelative);
                        Vector(0.0f, 0.0f, 0.0f, EndRelative);

                        for (int i = 0; i < 28; i++)
                        {
                            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction,
                                         o->Angle, o->HeadAngle);

                            b->TransformPosition(BoneTransform[69], StartRelative, StartPos, false);
                            b->TransformPosition(BoneTransform[49], EndRelative, EndPos, false);
                            CreateBlur(c, StartPos, EndPos, Light, 7);

                            fAnimationFrame += fSpeedPerFrame;
                        }
                    }
                }
                break;
                case MONSTER01_ATTACK2: {
                    if (4.0f <= o->AnimationFrame && o->AnimationFrame < 7.5f)
                    {
                        Vector(1.0f, 1.0f, 1.0f, Light);
                        Vector(0.0f, 0.0f, 0.0f, StartRelative);
                        Vector(0.0f, 0.0f, 0.0f, EndRelative);

                        for (int i = 0; i < 28; i++)
                        {
                            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction,
                                         o->Angle, o->HeadAngle);

                            b->TransformPosition(BoneTransform[69], StartRelative, StartPos, false);
                            b->TransformPosition(BoneTransform[49], EndRelative, EndPos, false);
                            CreateBlur(c, StartPos, EndPos, Light, 2);

                            fAnimationFrame += fSpeedPerFrame;
                        }
                    }
                }
                break;
                case MONSTER01_ATTACK3: {
                    if (4.5f <= o->AnimationFrame && o->AnimationFrame < 7.8f)
                    {
                        Vector(1.0f, 0.4f, 0.0f, Light);
                        Vector(0.0f, 0.0f, 0.0f, StartRelative);
                        Vector(0.0f, 0.0f, 0.0f, EndRelative);

                        for (int i = 0; i < 28; i++)
                        {
                            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction,
                                         o->Angle, o->HeadAngle);

                            b->TransformPosition(BoneTransform[69], StartRelative, StartPos, false);
                            b->TransformPosition(BoneTransform[49], EndRelative, EndPos, false);
                            CreateBlur(c, StartPos, EndPos, Light, 8);

                            fAnimationFrame += fSpeedPerFrame;
                        }
                    }
                }
                break;
            }  //attack switch end
        }
        break;

        case MODEL_QUARTER_MASTER: {
            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                vec3_t vLight;
                Vector(0.5f, 0.5f, 0.7f, vLight);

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
                    b->TransformPosition(BoneTransform[33], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[34], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, vLight, 0, false, 0);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;

        case MODEL_COMBAT_INSTRUCTOR: {
            switch (o->CurrentAction)
            {
                case MONSTER01_ATTACK1: {
                    if (4.0f <= o->AnimationFrame && o->AnimationFrame < 11.7f)
                    {
                        Vector(1.0f, 0.2f, 0.0f, Light);
                        Vector(0.0f, 0.0f, 0.0f, StartRelative);
                        Vector(0.0f, 0.0f, 0.0f, EndRelative);

                        for (int i = 0; i < 18; i++)
                        {
                            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction,
                                         o->Angle, o->HeadAngle);

                            b->TransformPosition(BoneTransform[36], StartRelative, StartPos, false);
                            b->TransformPosition(BoneTransform[37], EndRelative, EndPos, false);
                            CreateBlur(c, StartPos, EndPos, Light, 7);

                            fAnimationFrame += fSpeedPerFrame;
                        }
                    }
                }
                break;
                case MONSTER01_ATTACK2: {
                    if (4.0f <= o->AnimationFrame && o->AnimationFrame < 6.840f)
                    {
                        Vector(1.0f, 1.0f, 1.0f, Light);
                        Vector(0.0f, 0.0f, 0.0f, StartRelative);
                        Vector(0.0f, 0.0f, 0.0f, EndRelative);

                        for (int i = 0; i < 16; i++)
                        {
                            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction,
                                         o->Angle, o->HeadAngle);

                            b->TransformPosition(BoneTransform[36], StartRelative, StartPos, false);
                            b->TransformPosition(BoneTransform[37], EndRelative, EndPos, false);
                            CreateBlur(c, StartPos, EndPos, Light, 1);

                            fAnimationFrame += fSpeedPerFrame;
                        }
                    }
                }
                break;
                case MONSTER01_APEAR: {
                    if (4.0f <= o->AnimationFrame && o->AnimationFrame < 6.0f)
                    {
                        Vector(1.0f, 0.2f, 0.0f, Light);
                        Vector(0.0f, 0.0f, 0.0f, StartRelative);
                        Vector(0.0f, 0.0f, 0.0f, EndRelative);

                        for (int i = 0; i < 28; i++)
                        {
                            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction,
                                         o->Angle, o->HeadAngle);

                            b->TransformPosition(BoneTransform[36], StartRelative, StartPos, false);
                            b->TransformPosition(BoneTransform[37], EndRelative, EndPos, false);
                            CreateBlur(c, StartPos, EndPos, Light, 7);

                            fAnimationFrame += fSpeedPerFrame;
                        }
                    }
                }
                break;
            }  // attack switch end
        }
        break;
        case MODEL_OCELOT: {
            if (o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2)
            {
                vec3_t vLight;
                Vector(0.5f, 0.5f, 0.5f, vLight);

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
                    b->TransformPosition(BoneTransform[28], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[29], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, vLight, 0, false, 0);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_ERIC: {
            float Start_Frame = 0.f;
            float End_Frame   = 10.f;
            if ((o->AnimationFrame >= Start_Frame && o->AnimationFrame <= End_Frame &&
                 o->CurrentAction == MONSTER01_ATTACK1) ||
                (o->AnimationFrame >= Start_Frame && o->AnimationFrame <= End_Frame &&
                 o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(0.5f, 0.5f, 0.5f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 20.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 20; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, 0.f, StartRelative);
                    Vector(0.f, 0.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[37], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[38], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 0);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
    }  //switch end
}

bool GMEmpireGuardian1::RenderMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    vec3_t vLight, vPos;

    switch (o->Type)
    {
        case MODEL_RAYMOND: {
            if (g_isNotCharacterBuff(o) == true && g_isCharacterBuff(o, eBuff_Berserker) == true)
            {
                vec3_t vLightRage, vPosRage;

                int iBoneCount = b->NumBones;
                Vector(1.0f, 0.1f, 0.1f, vLightRage);
                for (int i = 0; i < iBoneCount; ++i)
                {
                    if (rand() % 6 > 0)
                        continue;
                    if (i % 5 == 0)
                    {
                        b->TransformByObjectBone(vPosRage, o, i);
                        CreateParticleFpsChecked(BITMAP_SMOKE, vPosRage, o->Angle, vLightRage, 50, 1.0f);
                        CreateParticleFpsChecked(BITMAP_SMOKELINE1 + rand() % 3, vPosRage, o->Angle, vLightRage, 0,
                                                 1.0f);
                    }
                }
            }
        }
            return true;
        case MODEL_LUCAS: {
            vec3_t vRelative;
            Vector(0.0f, 0.0f, 0.0f, vRelative);
            float fLumi1 = (sinf(WorldTime * 0.004f) + 0.9f) * 0.25f;

            Vector(0.05f + fLumi1, 0.75f + fLumi1, 0.35f + fLumi1, vLight);

            Vector(0.0f, 0.0f, -10.0f, vRelative);
            b->TransformByObjectBone(vPos, o, 41, vRelative);
            CreateSprite(BITMAP_LIGHT, vPos, 1.0f + fLumi1, vLight, o);

            Vector(0.0f, 0.0f, 10.0f, vRelative);
            b->TransformByObjectBone(vPos, o, 41, vRelative);
            CreateSprite(BITMAP_LIGHT, vPos, 1.0f + fLumi1, vLight, o);

            Vector(0.0f, 0.0f, -10.0f, vRelative);
            b->TransformByObjectBone(vPos, o, 42, vRelative);
            CreateSprite(BITMAP_LIGHT, vPos, 1.0f + fLumi1, vLight, o);

            Vector(0.0f, 0.0f, 10.0f, vRelative);
            b->TransformByObjectBone(vPos, o, 42, vRelative);
            CreateSprite(BITMAP_LIGHT, vPos, 1.0f + fLumi1, vLight, o);

            float fScale = 1.2f;
            for (int i = 50; i <= 55; ++i)
            {
                int iCurrentBoneIndex = i;

                Vector(0.0f, 6.0f, 0.0f, vRelative);
                b->TransformByObjectBone(vPos, o, iCurrentBoneIndex, vRelative);
                CreateSprite(BITMAP_LIGHT, vPos, fScale + fLumi1, vLight, o);

                fScale = fScale - 0.15f;
            }

            if (g_isNotCharacterBuff(o) == true && g_isCharacterBuff(o, eBuff_Berserker) == true)
            {
                vec3_t vLightRage, vPosRage;

                int iBoneCount = b->NumBones;
                Vector(1.0f, 0.1f, 0.1f, vLightRage);
                for (int i = 0; i < iBoneCount; ++i)
                {
                    if (rand() % 6 > 0)
                        continue;
                    if (i % 5 == 0)
                    {
                        b->TransformByObjectBone(vPosRage, o, i);
                        CreateParticleFpsChecked(BITMAP_SMOKE, vPosRage, o->Angle, vLightRage, 50, 1.0f);
                        CreateParticleFpsChecked(BITMAP_SMOKELINE1 + rand() % 3, vPosRage, o->Angle, vLightRage, 0,
                                                 1.0f);
                    }
                }
            }
        }
            return true;
        case MODEL_FRED: {
            if (g_isNotCharacterBuff(o) == true && g_isCharacterBuff(o, eBuff_Berserker) == true)
            {
                vec3_t vLightRage, vPosRage;

                int iBoneCount = b->NumBones;
                Vector(1.0f, 0.1f, 0.1f, vLightRage);
                for (int i = 0; i < iBoneCount; ++i)
                {
                    if (rand() % 6 > 0)
                        continue;
                    if (i % 5 == 0)
                    {
                        b->TransformByObjectBone(vPosRage, o, i);
                        CreateParticleFpsChecked(BITMAP_SMOKE, vPosRage, o->Angle, vLightRage, 50, 1.0f);
                        CreateParticleFpsChecked(BITMAP_SMOKELINE1 + rand() % 3, vPosRage, o->Angle, vLightRage, 0,
                                                 1.0f);
                    }
                }
            }
        }
            return true;
        case MODEL_DEVIL_LORD: {
            if (g_isNotCharacterBuff(o) == true && g_isCharacterBuff(o, eBuff_Berserker) == true)
            {
                vec3_t vLightRage, vPosRage;

                int iBoneCount = b->NumBones;
                Vector(1.0f, 0.1f, 0.1f, vLightRage);
                for (int i = 0; i < iBoneCount; ++i)
                {
                    if (rand() % 6 > 0)
                        continue;
                    if (i % 5 == 0)
                    {
                        b->TransformByObjectBone(vPosRage, o, i);
                        CreateParticleFpsChecked(BITMAP_SMOKE, vPosRage, o->Angle, vLightRage, 50, 1.0f);
                        CreateParticleFpsChecked(BITMAP_SMOKELINE1 + rand() % 3, vPosRage, o->Angle, vLightRage, 0,
                                                 1.0f);
                    }
                }
            }
        }
            return true;
        case MODEL_QUARTER_MASTER: {
            int i;
            Vector(0.5f, 0.5f, 0.8f, vLight);
            int iBoneNumbers[] = {10, 8, 12, 25};
            for (i = 1; i < 4; ++i)
            {
                b->TransformByObjectBone(vPos, o, iBoneNumbers[i]);
                CreateSprite(BITMAP_LIGHT, vPos, 3.1f, vLight, o);
            }

            if (o->AnimationFrame > 2 && o->AnimationFrame < 3)
            {
                o->m_dwTime = 0;
                b->TransformByObjectBone(vPos, o, 11);

                Vector(1.0f, 1.0f, 1.0f, vLight);
                CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, vLight, 4, 1.0f);
            }
        }
            return true;
        case MODEL_DEFENDER: {
        }
            return true;
        case MODEL_FORSAKER: {
            if (o->CurrentAction != MONSTER01_ATTACK1 && o->CurrentAction != MONSTER01_ATTACK2)
            {
                vec3_t vRelative;
                Vector(10.0f, 0.0f, 0.0f, vRelative);
                b->TransformPosition(o->BoneTransform[55], vRelative, vPos, true);
                float fLumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
                Vector(fLumi * 0.5f, fLumi * 0.5f, fLumi * 0.5f, vLight);
                CreateSprite(BITMAP_FLARE_BLUE, vPos, 1.5f, vLight, o);
                Vector(0.5f, 0.5f, 0.5f, vLight);
                CreateSprite(BITMAP_FLARE_BLUE, vPos, 1.2f, vLight, o, -WorldTime * 0.1f);
            }
        }
            return true;
    }

    return false;
}
