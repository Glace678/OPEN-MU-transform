// Purpose: First Empire Guardian monster simulation.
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

bool GMEmpireGuardian1::MoveMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (gMapManager.IsEmpireGuardian1() == false && gMapManager.IsEmpireGuardian2() == false &&
        gMapManager.IsEmpireGuardian3() == false && gMapManager.IsEmpireGuardian4() == false)
    {
        return false;
    }

    vec3_t vPos, Light;

    switch (o->Type)
    {
        case MODEL_RAYMOND: {
            if (!rand_fps_check(1))
            {
                break;
            }

            float  _fActSpdTemp = b->Actions[o->CurrentAction].PlaySpeed;
            vec3_t EndPos, EndRelative, Light, vPos;
            Vector(1.0f, 1.0f, 1.0f, Light);

            switch (o->CurrentAction)
            {
                case MONSTER01_STOP1:
                case MONSTER01_STOP2:
                case MONSTER01_ATTACK1:
                case MONSTER01_APEAR: {
                    {
                        vec3_t Light;

                        if (m_runtime.rageRaymond == true)
                        {
                            Vector(1.0f, 1.0f, 1.0f, Light);
                            CreateInferno(o->Position);

                            CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                            CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                            m_runtime.rageRaymond = false;
                        }
                    }
                }
                break;
                case MONSTER01_DIE:
                    break;
                case MONSTER01_WALK: {
                    Vector(0.9f, 0.2f, 0.1f, Light);
                    if (7.5f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
                    {
                        b->TransformByObjectBone(vPos, o, 54);
                        CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, Light, 0, 0.1f);
                    }
                    if (0.0f <= o->AnimationFrame && o->AnimationFrame < 1.0f)
                    {
                        b->TransformByObjectBone(vPos, o, 59);
                        CreateParticle(BITMAP_SMOKE + 1, vPos, o->Angle, Light, 0, 0.1f);
                    }
                }
                break;
                case MONSTER01_ATTACK2: {
                    if (o->AnimationFrame >= 2.5f && o->AnimationFrame < (2.5f + _fActSpdTemp))
                    {
                        Vector(0.0f, 0.0f, 100.0f, EndRelative);
                        b->TransformPosition(o->BoneTransform[31], EndRelative, EndPos, true);
                        CreateEffect(MODEL_SKILL_FURY_STRIKE, EndPos, o->Angle, Light, 1, o, -1, 0, 0, 0);
                    }
                }
                break;
                case MONSTER01_ATTACK3: {
                    if (o->AnimationFrame >= 7.0f && o->AnimationFrame < (7.0f + _fActSpdTemp))
                    {
                        CreateEffect(MODEL_CIRCLE, o->Position, o->Angle, o->Light, 0, 0, -1, 0, 0, 0);
                        CreateEffect(MODEL_CIRCLE_LIGHT, o->Position, o->Angle, o->Light, 0, 0, -1, 0, 0, 0);
                    }
                    Vector(o->Position[0] + rand() % 1024 - 512, o->Position[1] + rand() % 1024 - 512, o->Position[2],
                           EndPos);
                    CreateEffect(MODEL_FIRE, EndPos, o->Angle, o->Light);
                }
                break;
            }
        }
            return true;
        case MODEL_LUCAS: {
            switch (o->CurrentAction)
            {
                case MONSTER01_STOP1:
                case MONSTER01_STOP2:
                    break;
                case MONSTER01_WALK:
                    break;
                case MONSTER01_DIE: {
                    // 					float Scale = 0.3f;
                    // 					b->TransformByObjectBone( vPos, o, 30 );
                    // 					CreateParticle(BITMAP_SMOKE+1, vPos, o->Angle, o->Light, 1, Scale);
                    //
                    // 					b->TransformByObjectBone( vPos, o, 17 );
                    // 					CreateParticle(BITMAP_SMOKE+1, vPos, o->Angle, o->Light, 1, Scale);
                }
                break;
                case MONSTER01_ATTACK1: {
                    if (2.0f <= o->AnimationFrame && o->AnimationFrame < 15.0f)
                    {
                        vec3_t Light;
                        //Vector(0.3f, 0.3f, 0.3f, Light);
                        Vector(0.3f, 0.8f, 0.4f, Light);

                        vec3_t StartPos, StartRelative;
                        vec3_t EndPos, EndRelative;

                        float fActionSpeed =
                            b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                        float fSpeedPerFrame  = fActionSpeed / 10.f;
                        float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                        for (int i = 0; i < 25; i++)
                        {
                            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction,
                                         o->Angle, o->HeadAngle);

                            Vector(0.0f, 0.0f, 0.0f, StartRelative);
                            Vector(0.0f, 0.0f, 0.0f, EndRelative);

                            b->TransformPosition(BoneTransform[39], StartRelative, StartPos, false);
                            b->TransformPosition(BoneTransform[40], EndRelative, EndPos, false);
                            CreateBlur(c, StartPos, EndPos, Light, 0);

                            fAnimationFrame += fSpeedPerFrame;
                        }
                    }
                }
                break;
                case MONSTER01_ATTACK2: {
                    if (4.0f <= o->AnimationFrame && o->AnimationFrame < 4.4f)
                    {
                        int     SkillIndex = 9;
                        OBJECT* pObj       = o;
                        vec3_t  ap, P, dp;

                        VectorCopy(pObj->Position, ap);
                        CreateEffectFpsChecked(MODEL_DARK_SCREAM, pObj->Position, pObj->Angle, pObj->Light, 1, pObj,
                                               pObj->PKKey, SkillIndex);
                        CreateEffectFpsChecked(MODEL_DARK_SCREAM_FIRE, pObj->Position, pObj->Angle, pObj->Light, 1,
                                               pObj, pObj->PKKey, SkillIndex);

                        Vector(80.f, 0.f, 0.f, P);

                        pObj->Angle[2] += 10.f;

                        AngleMatrix(pObj->Angle, pObj->Matrix);
                        VectorRotate(P, pObj->Matrix, dp);
                        VectorAdd(dp, pObj->Position, pObj->Position);
                        CreateEffectFpsChecked(MODEL_DARK_SCREAM, pObj->Position, pObj->Angle, pObj->Light, 1, pObj,
                                               pObj->PKKey, SkillIndex);
                        CreateEffectFpsChecked(MODEL_DARK_SCREAM_FIRE, pObj->Position, pObj->Angle, pObj->Light, 1,
                                               pObj, pObj->PKKey, SkillIndex);

                        VectorCopy(ap, pObj->Position);
                        VectorCopy(pObj->Position, ap);
                        Vector(-80.f, 0.f, 0.f, P);
                        pObj->Angle[2] -= 20.f;

                        AngleMatrix(pObj->Angle, pObj->Matrix);
                        VectorRotate(P, pObj->Matrix, dp);
                        VectorAdd(dp, pObj->Position, pObj->Position);
                        CreateEffectFpsChecked(MODEL_DARK_SCREAM, pObj->Position, pObj->Angle, pObj->Light, 1, pObj,
                                               pObj->PKKey, SkillIndex);
                        CreateEffectFpsChecked(MODEL_DARK_SCREAM_FIRE, pObj->Position, pObj->Angle, pObj->Light, 1,
                                               pObj, pObj->PKKey, SkillIndex);
                        VectorCopy(ap, pObj->Position);
                    }

                    if (2.0f <= o->AnimationFrame && o->AnimationFrame < 15.0f)
                    {
                        vec3_t Light;
                        //Vector(0.3f, 0.3f, 0.3f, Light);
                        Vector(0.3f, 0.8f, 0.4f, Light);

                        vec3_t StartPos, StartRelative;
                        vec3_t EndPos, EndRelative;

                        float fActionSpeed =
                            b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                        float fSpeedPerFrame  = fActionSpeed / 10.f;
                        float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                        for (int i = 0; i < 25; i++)
                        {
                            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction,
                                         o->Angle, o->HeadAngle);

                            Vector(0.0f, 0.0f, 0.0f, StartRelative);
                            Vector(0.0f, 0.0f, 0.0f, EndRelative);

                            b->TransformPosition(BoneTransform[39], StartRelative, StartPos, false);
                            b->TransformPosition(BoneTransform[40], EndRelative, EndPos, false);
                            CreateBlur(c, StartPos, EndPos, Light, 0);

                            fAnimationFrame += fSpeedPerFrame;
                        }
                    }
                }
                break;
                case MONSTER01_ATTACK3: {
                    if (o->AnimationFrame >= 3.4f && o->AnimationFrame <= 9.0f)
                    {
                        RenderSkillEarthQuake(c, o, b, 12);
                    }

                    if (2.0f <= o->AnimationFrame && o->AnimationFrame < 15.0f)
                    {
                        vec3_t Light;
                        //Vector(0.3f, 0.3f, 0.3f, Light);
                        Vector(0.3f, 0.8f, 0.4f, Light);

                        vec3_t StartPos, StartRelative;
                        vec3_t EndPos, EndRelative;

                        float fActionSpeed =
                            b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                        float fSpeedPerFrame  = fActionSpeed / 10.f;
                        float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                        for (int i = 0; i < 25; i++)
                        {
                            b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction,
                                         o->Angle, o->HeadAngle);

                            Vector(0.0f, 0.0f, 0.0f, StartRelative);
                            Vector(0.0f, 0.0f, 0.0f, EndRelative);

                            b->TransformPosition(BoneTransform[39], StartRelative, StartPos, false);
                            b->TransformPosition(BoneTransform[40], EndRelative, EndPos, false);
                            CreateBlur(c, StartPos, EndPos, Light, 0);

                            fAnimationFrame += fSpeedPerFrame;
                        }
                    }
                }
                break;
                case MONSTER01_APEAR: {
                    {
                        vec3_t Light;

                        if (m_runtime.rageErcanne == true)
                        {
                            Vector(1.0f, 1.0f, 1.0f, Light);
                            CreateInferno(o->Position);

                            CreateEffectFpsChecked(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                            CreateEffectFpsChecked(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                            m_runtime.rageErcanne = false;
                        }
                    }
                }
                break;
            }
        }
            return true;
        case MODEL_FRED: {
            switch (o->CurrentAction)
            {
                case MONSTER01_STOP1:
                case MONSTER01_STOP2:
                    break;
                case MONSTER01_WALK:
                    break;
                case MONSTER01_DIE: {
                }
                break;
                case MONSTER01_ATTACK1: {
                }
                break;
                case MONSTER01_ATTACK2: {
                    float _fActSpdTemp = b->Actions[o->CurrentAction].PlaySpeed;
                    if (o->AnimationFrame >= 4.5f && o->AnimationFrame < (4.5f + _fActSpdTemp))
                    {
                        if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT)
                            break;  // #MG-35
                        CHARACTER* tc = &CharactersClient[c->TargetCharacter];
                        OBJECT*    to = &tc->Object;

                        vec3_t Angle, AngleRelative = {0.0f, 0.0f, 0.0f};
                        vec3_t v3PosTo = {to->Position[0], to->Position[1], to->Position[2]};
                        vec3_t v3RelativePos, v3StartPos;

                        Vector(o->Angle[0] + AngleRelative[0], o->Angle[1] + AngleRelative[1],
                               o->Angle[2] + AngleRelative[2], Angle);

                        Vector(0.0f, 0.0f, 0.0f, v3RelativePos);
                        b->TransformPosition(o->BoneTransform[20], v3RelativePos, v3StartPos, true);
                        CreateEffectFpsChecked(MODEL_DEASULER, v3StartPos, Angle, v3PosTo, 0, o, -1, 0, 0, 0, 1.8f);
                    }
                }
                break;
                case MONSTER01_ATTACK3: {
                    vec3_t Angle, p, Position;
                    float  Matrix[3][4];
                    Vector(0.f, -500.f, 0.f, p);
                    for (int j = 0; j < 3; j++)
                    {
                        Vector((float)(rand() % 90), 0.f, (float)(rand() % 360), Angle);
                        AngleMatrix(Angle, Matrix);
                        VectorRotate(p, Matrix, Position);
                        VectorSubtract(o->Position, Position, Position);
                        Position[2] += 120.f;
                        CreateJointFpsChecked(BITMAP_JOINT_HEALING, Position, o->Position, Angle, 17, o, 10.f);
                    }
                    vec3_t Light;
                    Vector(1.f, 0.1f, 0.f, Light);
                    Vector(0.f, 0.f, 0.f, p);
                    for (int i = 0; i < 10; i++)
                    {
                        b->TransformPosition(o->BoneTransform[rand() % 62], p, Position, true);
                        CreateParticleFpsChecked(BITMAP_LIGHT, Position, o->Angle, Light, 5,
                                                 0.5f + (rand() % 100) / 50.f);

                        b->TransformPosition(o->BoneTransform[50], p, Position, true);
                        CreateParticleFpsChecked(BITMAP_LIGHT, Position, o->Angle, Light, 5,
                                                 0.5f + (rand() % 100) / 50.f);
                    }

                    float _fActSpdTemp = b->Actions[o->CurrentAction].PlaySpeed;

                    if (o->AnimationFrame >= 4.5f && o->AnimationFrame < (4.5f + _fActSpdTemp))

                    {
                        vec3_t EndPos, EndRelative;

                        Vector(0.0f, 0.0f, 0.0f, EndRelative);
                        b->TransformPosition(o->BoneTransform[11], EndRelative, EndPos, true);
                        CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE, EndPos, o->Angle, Light, 1, o, -1, 0, 0);
                    }
                }
                break;
                case MONSTER01_APEAR: {
                    {
                        vec3_t Light;

                        if (m_runtime.rageDaesuler == true)
                        {
                            Vector(1.0f, 1.0f, 1.0f, Light);
                            CreateInferno(o->Position);

                            CreateEffectFpsChecked(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                            CreateEffectFpsChecked(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                            m_runtime.rageDaesuler = false;
                        }
                    }
                }
                break;
            }
        }
        break;
        case MODEL_DEVIL_LORD: {
            //wing node 1,2,3
            Vector(1.0f, 0.8f, 0.2f, Light);
            b->TransformByObjectBone(vPos, o, 81);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 0.5f, Light, o);
            b->TransformByObjectBone(vPos, o, 82);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 1.3f, Light, o);
            b->TransformByObjectBone(vPos, o, 83);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 2.0f, Light, o);

            //wing node 4,5,6
            Vector(1.0f, 0.8f, 0.2f, Light);
            b->TransformByObjectBone(vPos, o, 105);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 0.5f, Light, o);
            b->TransformByObjectBone(vPos, o, 104);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 1.3f, Light, o);
            b->TransformByObjectBone(vPos, o, 103);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 2.0f, Light, o);

            //head
            Vector(1.0f, 0.8f, 0.2f, Light);
            b->TransformByObjectBone(vPos, o, 10);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 1.5f, Light, o);

            //neak
            Vector(1.0f, 0.8f, 0.2f, Light);
            b->TransformByObjectBone(vPos, o, 9);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 2.0f, Light, o);

            //spine
            Vector(1.0f, 0.8f, 0.2f, Light);
            b->TransformByObjectBone(vPos, o, 6);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 4.0f, Light, o);

            //L arm
            Vector(1.0f, 0.8f, 0.2f, Light);
            b->TransformByObjectBone(vPos, o, 13);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 2.0f, Light, o);
            b->TransformByObjectBone(vPos, o, 30);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 2.0f, Light, o);

            //R arm
            Vector(1.0f, 0.8f, 0.2f, Light);
            b->TransformByObjectBone(vPos, o, 32);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 2.0f, Light, o);
            b->TransformByObjectBone(vPos, o, 75);
            CreateSprite(BITMAP_LIGHT_RED, vPos, 2.0f, Light, o);

            //sword
            float Luminosity = sinf(WorldTime * 0.003f) * 0.2f + 0.6f;
            Vector(1.0f * Luminosity, 0.5f * Luminosity, 0.4f * Luminosity, Light);

            int temp[] = {49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 71, 72};

            for (int i = 0; i < 21; i++)
            {
                b->TransformByObjectBone(vPos, o, temp[i]);
                CreateSprite(BITMAP_LIGHTMARKS, vPos, 0.6f, Light, o);
            }
            b->TransformByObjectBone(vPos, o, 68);
            CreateSprite(BITMAP_LIGHTMARKS, vPos, 0.3f, Light, o);
            b->TransformByObjectBone(vPos, o, 69);
            CreateSprite(BITMAP_LIGHTMARKS, vPos, 0.2f, Light, o);
            b->TransformByObjectBone(vPos, o, 70);
            CreateSprite(BITMAP_LIGHTMARKS, vPos, 0.3f, Light, o);

            // Action definition
            float _fActSpdTemp = b->Actions[o->CurrentAction].PlaySpeed;

            switch (o->CurrentAction)
            {
                case MONSTER01_STOP1:
                case MONSTER01_STOP2:
                    break;
                case MONSTER01_WALK:
                    break;
                case MONSTER01_DIE: {
                }
                break;
                case MONSTER01_ATTACK1: {
                }
                break;
                case MONSTER01_ATTACK2: {
                    if (o->AnimationFrame >= 2.5f && o->AnimationFrame < (2.5f + _fActSpdTemp))
                    {
                        vec3_t EndPos, EndRelative;

                        Vector(0.0f, 0.0f, 100.0f, EndRelative);
                        b->TransformPosition(o->BoneTransform[11], EndRelative, EndPos, true);
                        CreateEffectFpsChecked(MODEL_SKILL_FURY_STRIKE, EndPos, o->Angle, Light, 1, o, -1, 0, 0);
                    }
                }
                break;
                case MONSTER01_ATTACK3: {
                    if (o->AnimationFrame >= 3.4f && o->AnimationFrame <= 9.0f)
                    {
                        RenderSkillEarthQuake(c, o, b, 12);
                    }
                }
                break;
                case MONSTER01_APEAR: {
                    {
                        vec3_t Light;

                        if (m_runtime.rageGallia == true)
                        {
                            Vector(1.0f, 1.0f, 1.0f, Light);
                            CreateInferno(o->Position);

                            CreateEffectFpsChecked(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                            CreateEffectFpsChecked(MODEL_CIRCLE, o->Position, o->Angle, Light, 4, o);
                            m_runtime.rageGallia = false;
                        }
                    }
                }
                break;
            }
        }
            return true;

        case MODEL_COMBAT_INSTRUCTOR: {
            switch (o->CurrentAction)
            {
                case MONSTER01_WALK: {
                    Vector(0.5f, 0.2f, 0.1f, o->Light);

                    if (7.0f <= o->AnimationFrame && o->AnimationFrame < 8.0f)
                    {
                        b->TransformByObjectBone(vPos, o, 53);
                        vPos[2] += 25.0f;
                        CreateParticleFpsChecked(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1);
                    }
                    if (1.0f <= o->AnimationFrame && o->AnimationFrame < 2.0f)
                    {
                        b->TransformByObjectBone(vPos, o, 48);
                        vPos[2] += 25.0f;
                        CreateParticleFpsChecked(BITMAP_SMOKE + 1, vPos, o->Angle, o->Light, 1);
                    }
                }
                break;
                case MONSTER01_ATTACK1: {
                }
                break;
                case MONSTER01_ATTACK2: {
                }
                break;
                case MONSTER01_APEAR: {
                    if (o->AnimationFrame >= 5.0f && o->AnimationFrame <= 5.8f)
                    {
                        CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 1);
                        CreateEffectFpsChecked(MODEL_WAVES, o->Position, o->Angle, o->Light, 1);
                        CreateEffectFpsChecked(MODEL_PIERCING2, o->Position, o->Angle, o->Light);
                        PlayBuffer(SOUND_ATTACK_SPEAR);
                    }
                }
                break;
            }
        }
            return true;
        case MODEL_DEFENDER: {
            // HeadTargetAngle
            switch (o->CurrentAction)
            {
                case MONSTER01_ATTACK1: {
                }
                break;
                case MONSTER01_ATTACK2: {
                    if (4.0f <= o->AnimationFrame && o->AnimationFrame < 5.0f)
                    {
                        vec3_t vLook, vPosition, vLight;
                        float  matRotate[3][4];
                        Vector(0.0f, -100.0f, 100.0f, vPosition);
                        AngleMatrix(o->Angle, matRotate);
                        VectorRotate(vPosition, matRotate, vLook);
                        VectorAdd(o->Position, vLook, vPosition);

                        Vector(0.8f, 0.8f, 1.0f, vLight);

                        CreateEffectFpsChecked(MODEL_EFFECT_EG_GUARDIANDEFENDER_ATTACK2, vPosition, o->Angle, vLight, 0,
                                               o);
                    }
                }
                break;
                case MONSTER01_APEAR: {
                    VectorCopy(o->EyeRight3, o->Angle);
                }
                break;
            };
            VectorCopy(o->Angle, o->EyeRight3);
        }
            return true;
        case MODEL_FORSAKER: {
            vec3_t vRelative, vLight, vPos;
            switch (o->CurrentAction)
            {
                case MONSTER01_STOP1:
                case MONSTER01_STOP2:
                case MONSTER01_WALK: {
                    Vector(10.0f, 0.0f, 0.0f, vRelative);
                    b->TransformPosition(o->BoneTransform[55], vRelative, vPos, true);
                    float fLumi = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
                    Vector(fLumi * 0.5f, fLumi * 0.5f, fLumi * 0.5f, vLight);
                    CreateSprite(BITMAP_FLARE_BLUE, vPos, 1.5f, vLight, o);
                    Vector(0.5f, 0.5f, 0.5f, vLight);

                    CreateSprite(BITMAP_FLARE_BLUE, vPos, 1.2f, vLight, o, -WorldTime * 0.1f);
                }
                break;
                case MONSTER01_DIE:
                    break;
                case MONSTER01_ATTACK1: {
                    Vector(10.0f, 0.0f, 0.0f, vRelative);
                    b->TransformPosition(o->BoneTransform[55], vRelative, vPos, true);
                    float fLumi  = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
                    float fScale = (sinf(WorldTime * 0.001f) + 1.0f) * 0.5f + 1.0f;
                    Vector(fLumi * 0.5f, fLumi * 0.5f, fLumi * 0.5f, vLight);
                    CreateSprite(BITMAP_FLARE_RED, vPos, 1.5f, vLight, o);
                    Vector(0.5f, 0.5f, 0.5f, vLight);
                    CreateSprite(BITMAP_FLARE_RED, vPos, 1.2f * fScale * o->AnimationFrame * 0.15f, vLight, o,
                                 -WorldTime * 0.1f);

                    if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT)
                        break;  // #MG-35
                    CHARACTER* tc = &CharactersClient[c->TargetCharacter];
                    OBJECT*    to = &tc->Object;

                    if (o->AnimationFrame > 10)
                    {
                        vec3_t p, Angle;
                        Vector(0.0f, 0.0f, 0.0f, p);
                        Vector(0.88f, 0.12f, 0.08f, vLight);
                        b->TransformPosition(o->BoneTransform[55], p, vPos, true);
                        Vector(-60.0f, 0.0f, o->Angle[2], Angle);
                        Vector(-60.0f, 0.0f, o->Angle[2], Angle);
                        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, vPos, to->Position, Angle, 27, to, 50.0f, -1, 0, 0,
                                              0, vLight);
                        CreateJointFpsChecked(BITMAP_JOINT_THUNDER, vPos, to->Position, Angle, 27, to, 10.0f, -1, 0, 0,
                                              0, vLight);
                        CreateParticleFpsChecked(BITMAP_ENERGY, vPos, o->Angle, vLight);
                    }
                }
                break;
                case MONSTER01_ATTACK2: {
                    Vector(10.0f, 0.0f, 0.0f, vRelative);
                    b->TransformPosition(o->BoneTransform[55], vRelative, vPos, true);
                    float fLumi  = (sinf(WorldTime * 0.001f) + 1.0f) * 0.3f + 0.4f;
                    float fScale = (sinf(WorldTime * 0.001f) + 1.0f) * 0.5f + 1.0f;
                    Vector(fLumi * 0.5f, fLumi * 0.5f, fLumi * 0.5f, vLight);
                    CreateSprite(BITMAP_FLARE_BLUE, vPos, 1.5f, vLight, o);
                    Vector(0.5f, 0.5f, 0.5f, vLight);
                    //CreateSprite(BITMAP_FLARE_BLUE, vPos, 1.2f, vLight, o, -WorldTime*0.1f);
                    CreateSprite(BITMAP_FLARE_BLUE, vPos, 1.2f * fScale * o->AnimationFrame * 0.15f, vLight, o,
                                 -WorldTime * 0.1f);

                    if (c->TargetCharacter < 0 || c->TargetCharacter >= MAX_CHARACTERS_CLIENT)
                        break;  // #MG-35
                    CHARACTER* tc = &CharactersClient[c->TargetCharacter];
                    OBJECT*    to = &tc->Object;

                    if (o->AnimationFrame > 4.5f && o->AnimationFrame <= 4.8f)
                        CreateEffectFpsChecked(BITMAP_MAGIC + 1, to->Position, to->Angle, to->Light, 1, to);
                }
                break;
            }
        }
            return true;
    }  //switch end

    return false;
}
