// Purpose: Raklion monster simulation hooks.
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

bool CGM_Raklion::MoveMonsterVisual(OBJECT* o, BMD* b)
{
    if (IsIceCity() == false)
        return false;

    switch (o->Type)
    {
        case MODEL_ICE_WALKER: {
            switch (o->CurrentAction)
            {
                case MONSTER01_ATTACK2: {
                    if (o->AnimationFrame > 4.4f && o->AnimationFrame < 4.7f)
                    {
                        //const float OFFSETLEN = 250.0f, POS_HEIGHT = 220.0f;
                        const float ANG_REVISION = 20.0f;

                        vec3_t v3Pos, v3Ang_, v3BasisPos;

                        //vec3_t v3Dir_, v3Dir;
                        //float  matRotation[3][4];

                        // a. Bipad Header
                        b->TransformByObjectBone(v3BasisPos, o, 8);

                        // b. Position Position
                        VectorCopy(v3BasisPos, v3Pos);
                        /*
                VectorCopy( o->Position, v3Pos );
                Vector( 0.0f, -1.0f, 0.0f, v3Dir_ );

                  AngleMatrix( o->Angle, matRotation );
                  VectorRotate( v3Dir_, matRotation, v3Dir );

                    v3Pos[0] = v3BasisPos[0] + ( v3Dir[0] * OFFSETLEN );
                    v3Pos[1] = v3BasisPos[1] + ( v3Dir[1] * OFFSETLEN );
                    v3Pos[2] = v3BasisPos[2] + ( v3Dir[2] * OFFSETLEN ); // POS_HEIGHT;
                    v3Pos[2] = v3BasisPos[2] + POS_HEIGHT;				// Position adjustment
                */

                        VectorCopy(o->Angle, v3Ang_);
                        v3Ang_[0] = v3Ang_[0] + ANG_REVISION;

                        CreateEffect(MODEL_STREAMOFICEBREATH, v3Pos, o->Angle, o->Light, 0, 0, -1, 0, 0, 0, 0.2f, -1);
                    }
                }
                break;
                case MONSTER01_DIE: {
                    vec3_t vPos, vRelative;
                    Vector(0.f, 0.f, 0.f, vRelative);

                    float Scale = 3.5f;
                    Vector(1.f, 1.f, 1.f, o->Light);
                    b->TransformByObjectBone(vPos, o, 6);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 3, Scale);
                    b->TransformByObjectBone(vPos, o, 79);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 53, Scale);
                }
                break;
                default: {
                }
                break;
            }  // switch( o->CurrentAction )
        }
        break;
        case MODEL_GIANT_MAMMOTH: {
            float  fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
            vec3_t Light;
            vec3_t EndPos, EndRelative;
            Vector(1.f, 1.f, 1.f, Light);

            if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->AnimationFrame >= 8.0f && o->AnimationFrame < (8.0f + fActionSpeed))
                {
                    Vector(0.0f, 0.0f, 0.0f, EndRelative);
                    b->TransformPosition(o->BoneTransform[28], EndRelative, EndPos, true);
                    Vector(0.7f, 0.7f, 1.f, Light);
                    CreateParticle(BITMAP_CLUD64, EndPos, o->Angle, Light, 7, 2.0f);
                    CreateParticle(BITMAP_CLUD64, EndPos, o->Angle, Light, 7, 2.0f);
                    Vector(0.9f, 0.9f, 0.9f, Light);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 13);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 13);

                    for (int iu = 0; iu < 60; iu++)
                    {
                        Vector(0.4f, 0.8f, 0.9f, Light);
                        CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, EndPos, o->Angle, Light, 0);
                    }
                }
            }
            else
            {
                vec3_t vPos, vRelative;
                Vector(0.f, 0.f, 0.f, vRelative);
                if (o->CurrentAction == MONSTER01_DIE)
                {
                    float Scale = 3.5f;
                    Vector(1.f, 1.f, 1.f, o->Light);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_TAIL", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 53, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_TAIL_1", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 3, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_TAIL_2", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 53, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_SPAIN_1", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 3, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_SPAIN_2", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 53, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_SPAIN_3", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 3, Scale);
                }
            }
            /*
        else
        if(o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
        {
            if(rand_fps_check(10)) {
                CreateParticle ( BITMAP_SMOKE+1, o->Position, o->Angle, Light );
            }
        }
        */
        }
        break;
        case MODEL_ICE_GIANT: {
        }
        break;
        case MODEL_COOLUTIN: {
            if (o->AnimationFrame >= 1.7f && o->AnimationFrame <= 2.0f)
            {
                switch (o->CurrentAction)
                {
                    case MONSTER01_ATTACK1: {
                        const float fSize = 1.0f;
                        vec3_t      vLight, vPos;
                        BMD*        b = &Models[o->Type];

                        Vector(0.4f, 0.6f, 1.0f, vLight);
                        b->TransformByObjectBone(vPos, o, 19);
                        CreateEffect(MODEL_1_STREAMBREATHFIRE, vPos, o->Angle, vLight, 0, 0, -1, 0, 0, 0, fSize, -1);
                    }
                    break;
                    case MONSTER01_ATTACK2: {
                        const float fSize = 1.0f;
                        vec3_t      vLight, vPos;
                        BMD*        b = &Models[o->Type];

                        Vector(0.0f, 0.9f, 0.1f, vLight);
                        b->TransformByObjectBone(vPos, o, 19);
                        CreateEffect(MODEL_1_STREAMBREATHFIRE, vPos, o->Angle, vLight, 0, 0, -1, 0, 0, 0, fSize, -1);
                    }
                    break;
                }  // switch(o->CurrentAction)
            }  // if( o->AnimationFrame >= 1.7f && o->AnimationFrame <= 2.0f )

            if (o->AnimationFrame <= 8.0f)
            {
                switch (o->CurrentAction)
                {
                    case MONSTER01_DIE: {
                        vec3_t vPos, vLight;

                        if (rand() % 3 != 0)
                        {
                            for (int i = 0; i < b->NumBones; ++i)
                            {
                                b->TransformByObjectBone(vPos, o, i);
                                if (rand_fps_check(5))
                                {
                                    Vector(0.0f, 1.f, 0.2f, vLight);
                                    CreateParticle(BITMAP_WATERFALL_5, vPos, o->Angle, vLight, 8, 2.0f);
                                }
                                if (rand_fps_check(5))
                                {
                                    Vector(0.1f, 1.f, 0.1f, vLight);
                                    CreateParticle(BITMAP_WATERFALL_3, vPos, o->Angle, vLight, 8, 2.5f);
                                }
                            }
                        }

                        if (rand_fps_check(3))
                        {
                            VectorCopy(o->Position, vPos);
                            vPos[0] += (float)(rand() % 200 - 100);
                            vPos[1] += (float)(rand() % 200 - 100);
                            Vector(1.0f, 1.f, 1.f, vLight);
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 1, 0.5f);
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 24, 1.25f);

                            VectorCopy(o->Position, vPos);
                            vPos[0] += (float)(rand() % 250 - 125);
                            vPos[1] += (float)(rand() % 250 - 125);
                            Vector(0.1f, 1.0f, 0.1f, vLight);
                            CreateEffect(BITMAP_CLOUD, vPos, o->Angle, vLight, 0, NULL, -1, 0, 0, 0, 1.0f);

                            Vector(1.0f, 1.0f, 1.0f, vLight);
                            vPos[2] += 50.f;
                            CreateParticle(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 5, 0.75f);
                        }
                    }  // case MONSTER01_DIE:
                    break;
                }  // switch(o->CurrentAction)
            }
        }
        break;
        case MODEL_IRON_KNIGHT: {
        }
        break;
        case MODEL_SELUPAN: {
            if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                vec3_t vLight, vPos;

                if (o->AnimationFrame >= 3.7f && o->AnimationFrame <= 4.f)
                {
                    Vector(0.2f, 0.4f, 1.f, vLight);
                    VectorCopy(o->Position, vPos);
                    vPos[1] += 30.f;
                    CreateEffect(MODEL_RAKLION_BOSS_MAGIC, vPos, o->Angle, vLight, 0, o, -1, 0, 0, 0, 1.5f);

                    Vector(0.2f, 0.4f, 1.f, vLight);
                    for (int i = 0; i < 20; ++i)
                    {
                        vPos[0]      = Hero->Object.Position[0] + (float)(rand() % 20 - 10) * 80.0f + 500.0f;
                        vPos[1]      = Hero->Object.Position[1] + (float)(rand() % 20 - 10) * 80.0f + 200.0f;
                        vPos[2]      = Hero->Object.Position[2] + 300.0f + (float)(rand() % 10) * 100.0f;
                        float fScale = 1.0f + (rand() % 10) / 5.0f;
                        int   iIndex = MODEL_EFFECT_BROKEN_ICE1;
                        if (rand_fps_check(2))
                        {
                            iIndex = MODEL_EFFECT_BROKEN_ICE3;
                        }
                        CreateEffect(iIndex, vPos, o->Angle, vLight, 1, NULL, -1, 0, 0, 0, fScale);
                    }
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                vec3_t vLight, vPos, vAngle;

                Vector(0.0f, 0.9f, 0.1f, vLight);
                b->TransformByObjectBone(vPos, o, 0);
                CreateParticle(BITMAP_WATERFALL_3, vPos, o->Angle, vLight, 11, 2.f);

                CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 52, 2.f);

                if (o->AnimationFrame >= 6.8f && o->AnimationFrame <= 7.f)
                {
                    float  Matrix[3][4];
                    vec3_t vDirection, vDirection2;
                    VectorCopy(o->Position, vPos);
                    vPos[2] += 100.f;
                    float fAngle = 0.f;
                    Vector(0.f, 0.f, 0.f, vAngle);
                    for (int i = 0; i < 5; ++i)
                    {
                        Vector(0.f, 20.f, 0.f, vDirection);
                        fAngle = o->Angle[2] + 150.f + i * 20.f;
                        Vector(0.f, 0.f, fAngle, vAngle);
                        AngleMatrix(vAngle, Matrix);
                        VectorRotate(vDirection, Matrix, vDirection2);
                        CreateEffect(MODEL_MOONHARVEST_MOON, vPos, vDirection2, vLight, 1, NULL, -1, 0, 0, 0, 0.4f);
                    }
                }
            }
            else if (o->CurrentAction == MONSTER01_ATTACK3)
            {
                vec3_t vLight, vPos, vAngle, vPos2;
                float  Matrix[3][4];

                Vector(0.3f, 0.5f, 1.f, vLight);

                if (o->AnimationFrame >= 6.6f && o->AnimationFrame <= 7.f)
                {
                    CreateEffect(BITMAP_DAMAGE_01_MONO, o->Position, o->Angle, vLight, 0);

                    for (int i = 0; i < 3; ++i)
                    {
                        Vector(0.f, 200.f, 0.f, vPos);
                        Vector(0.f, 0.f, (i * 120.f), vAngle);
                        AngleMatrix(vAngle, Matrix);
                        VectorRotate(vPos, Matrix, vPos2);
                        VectorAdd(vPos2, o->Position, vPos2);
                        CreateEffect(BITMAP_FIRE_HIK2_MONO, vPos2, o->Angle, vLight, 0, o);
                    }

                    Vector(0.0f, 0.0f, 1.f, vLight);
                    CreateEffect(BITMAP_FIRE_HIK2_MONO, o->Position, o->Angle, vLight, 1, o);

                    Vector(0.1f, 0.2f, 1.f, vLight);
                    CreateEffect(MODEL_RAKLION_BOSS_CRACKEFFECT, o->Position, o->Angle, vLight, 0, o, -1, 0, 0, 0, 2.f);
                }
            }
            else if (o->CurrentAction == MONSTER01_APEAR)
            {
                vec3_t vLight, vPos, vAngle, vPos2;
                float  Matrix[3][4];
                float  fScale = 1.f;

                if (o->AnimationFrame <= 3.f)
                {
                    Vector(0.3f, 0.5f, 1.f, vLight);

                    for (int i = 0; i < 1; ++i)
                    {
                        VectorCopy(o->Position, vPos);
                        vPos[0] += (rand() % 2000 - 1000.f);
                        vPos[1] += (rand() % 2000 - 1000.f);
                        vPos[2] = 500.f + rand() % 100;

                        fScale     = 2.0f + (rand() % 20) / 5.0f;
                        int iIndex = MODEL_EFFECT_BROKEN_ICE1;

                        CreateEffect(iIndex, vPos, o->Angle, vLight, 2, NULL, -1, 0, 0, 0, fScale);

                        VectorCopy(o->Position, vPos);
                        vPos[0] += (rand() % 2000 - 1000.f);
                        vPos[1] += (rand() % 2000 - 1000.f);
                        vPos[2] = 500.f + rand() % 100;

                        fScale = 0.5f + (rand() % 10) / 5.0f;
                        iIndex = MODEL_EFFECT_BROKEN_ICE3;

                        CreateEffect(iIndex, vPos, o->Angle, vLight, 2, NULL, -1, 0, 0, 0, fScale);

                        VectorCopy(o->Position, vPos);
                        vPos[0] += (rand() % 2000 - 1000.f);
                        vPos[1] += (rand() % 2000 - 1000.f);
                        vPos[2] = 500.f + rand() % 100;

                        Vector(1.f, 0.8f, 0.8f, vLight);
                        fScale = 0.05f + (rand() % 10) / 20.0f;
                        CreateEffect(MODEL_FALL_STONE_EFFECT, vPos, o->Angle, vLight, 2, NULL, -1, 0, 0, 0, fScale);

                        Vector(0.7f, 0.7f, 0.8f, vLight);
                        vPos[0] += (float)(rand() % 80 - 40);
                        vPos[1] += (float)(rand() % 80 - 40);
                        CreateParticle(BITMAP_WATERFALL_3 + (rand() % 2), vPos, o->Angle, vLight, 2);
                    }
                }

                if (o->AnimationFrame >= 5.f && o->AnimationFrame <= 7.f)
                {
                    EarthQuake = (float)(rand() % 4 - 2) * 1.0f;

                    if (o->AnimationFrame >= 5.6f && o->AnimationFrame <= 6.1f)
                    {
                        Vector(0.3f, 0.5f, 1.f, vLight);

                        CreateEffect(BITMAP_DAMAGE_01_MONO, o->Position, o->Angle, vLight, 0);

                        for (int i = 0; i < 3; ++i)
                        {
                            Vector(0.f, 200.f, 0.f, vPos);
                            Vector(0.f, 0.f, (i * 120.f), vAngle);
                            AngleMatrix(vAngle, Matrix);
                            VectorRotate(vPos, Matrix, vPos2);
                            VectorAdd(vPos2, o->Position, vPos2);
                            CreateEffect(BITMAP_FIRE_HIK2_MONO, vPos2, o->Angle, vLight, 0, o);
                        }

                        Vector(0.0f, 0.0f, 1.f, vLight);
                        CreateEffect(BITMAP_FIRE_HIK2_MONO, o->Position, o->Angle, vLight, 1, o);

                        Vector(0.1f, 0.2f, 1.f, vLight);
                        CreateEffect(MODEL_RAKLION_BOSS_CRACKEFFECT, o->Position, o->Angle, vLight, 0, o, -1, 0, 0, 0,
                                     2.f);

                        PlayBuffer(SOUND_KANTURU_3RD_MAYAHAND_ATTACK2);
                    }
                }
                else
                {
                    EarthQuake = 0.f;
                }
            }
            else if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame <= 8.f)
            {
                vec3_t vPos, vLight;

                if (rand() % 3 != 0)
                {
                    for (int i = 0; i < b->NumBones; ++i)
                    {
                        b->TransformByObjectBone(vPos, o, i);
                        if (rand_fps_check(5))
                        {
                            Vector(0.0f, 1.f, 0.2f, vLight);
                            CreateParticle(BITMAP_WATERFALL_5, vPos, o->Angle, vLight, 8, 2.0f);
                        }
                        if (rand_fps_check(5))
                        {
                            Vector(0.1f, 1.f, 0.1f, vLight);
                            CreateParticle(BITMAP_WATERFALL_3, vPos, o->Angle, vLight, 8, 2.5f);
                        }
                    }
                }

                if (rand_fps_check(3))
                {
                    VectorCopy(o->Position, vPos);
                    vPos[0] += (float)(rand() % 400 - 200);
                    vPos[1] += (float)(rand() % 400 - 200);
                    Vector(1.0f, 1.f, 1.f, vLight);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 1, 1.f);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 24, 2.5f);

                    VectorCopy(o->Position, vPos);
                    vPos[0] += (float)(rand() % 500 - 250);
                    vPos[1] += (float)(rand() % 500 - 250);
                    Vector(0.1f, 1.0f, 0.1f, vLight);
                    CreateEffect(BITMAP_CLOUD, vPos, o->Angle, vLight, 0, NULL, -1, 0, 0, 0, 2.0f);

                    Vector(1.0f, 1.0f, 1.0f, vLight);
                    vPos[2] += 50.f;
                    CreateParticle(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 5, 1.5f);
                }
            }

            if (m_byDetailState >= BATTLE_OF_SELUPAN_PATTERN_3 && m_byDetailState <= BATTLE_OF_SELUPAN_PATTERN_7)
            {
                vec3_t vLight;
                float  fScale = 1.0f;
                if (m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_3 || m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_4)
                {
                    fScale = 0.5f;
                }
                else if (m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_5)
                {
                    fScale = 1.0f;
                }
                else if (m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_6 ||
                         m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_7)
                {
                    fScale = 1.5f;
                }

                Vector(1.0f, 0.1f, 0.1f, vLight);
                for (int k = 0; k < 1; ++k)
                {
                    if (rand_fps_check(2))
                    {
                        vec3_t vPos1, vPos2;
                        b->TransformByObjectBone(vPos1, o, 34);
                        CreateParticle(BITMAP_SMOKE, vPos1, o->Angle, vLight, 50, fScale);
                        CreateParticle(BITMAP_SMOKELINE1 + rand() % 3, vPos1, o->Angle, vLight, 0, fScale);

                        b->TransformByObjectBone(vPos2, o, 52);
                        CreateParticle(BITMAP_SMOKE, vPos2, o->Angle, vLight, 50, fScale);
                        CreateParticle(BITMAP_SMOKELINE1 + rand() % 3, vPos2, o->Angle, vLight, 0, fScale);

                        if (m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_6 ||
                            m_byDetailState == BATTLE_OF_SELUPAN_PATTERN_7)
                        {
                            CreateParticle(BITMAP_FIRE_HIK1_MONO, vPos1, o->Angle, vLight, 0, o->Scale);
                            CreateParticle(BITMAP_FIRE_HIK1_MONO, vPos2, o->Angle, vLight, 0, o->Scale);
                        }
                    }
                }
            }
        }
        break;
        case MODEL_SPIDER_EGGS_1:
        case MODEL_SPIDER_EGGS_2:
        case MODEL_SPIDER_EGGS_3: {
            if (o->CurrentAction == MONSTER01_DIE && o->AnimationFrame <= 12.f)
            {
                vec3_t vPos, vLight;

                for (int i = 0; i < 1; ++i)
                {
                    VectorCopy(o->Position, vPos);

                    if (i == 0)
                    {
                        vPos[0] += 100.f;
                    }
                    else if (i == 1)
                    {
                        vPos[0] += 100.f;
                        vPos[1] += 100.f;
                    }

                    vPos[0] += rand() % 60 - 30.f;
                    vPos[1] += rand() % 60 - 30.f;
                    vPos[2] += rand() % 20 - 10.f;
                    Vector(0.2f, 0.4f, 1.0f, vLight);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 11, 1.2f);

                    if (rand_fps_check(2))
                    {
                        VectorCopy(o->Position, vPos);
                        vPos[0] += (float)(rand() % 200 - 100);
                        vPos[1] += (float)(rand() % 200 - 100);
                        Vector(0.2f, 0.4f, 1.0f, vLight);
                        CreateEffect(BITMAP_CLOUD, vPos, o->Angle, vLight, 0, NULL, -1, 0, 0, 0, 1.0f);
                    }
                }
            }
        }
        break;
        case MODEL_DARK_MAMMOTH: {
            float  fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
            vec3_t Light;
            vec3_t EndPos, EndRelative;
            Vector(1.f, 1.f, 1.f, Light);

            if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                if (o->AnimationFrame >= 8.0f && o->AnimationFrame < (8.0f + fActionSpeed))
                {
                    Vector(0.0f, 0.0f, 0.0f, EndRelative);
                    b->TransformPosition(o->BoneTransform[28], EndRelative, EndPos, true);
                    Vector(0.7f, 0.7f, 1.f, Light);
                    CreateParticle(BITMAP_CLUD64, EndPos, o->Angle, Light, 7, 2.0f);
                    CreateParticle(BITMAP_CLUD64, EndPos, o->Angle, Light, 7, 2.0f);
                    Vector(0.9f, 0.9f, 0.9f, Light);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 8);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 13);
                    CreateEffect(BITMAP_SHOCK_WAVE, EndPos, o->Angle, Light, 13);

                    for (int iu = 0; iu < 60; iu++)
                    {
                        Vector(0.4f, 0.8f, 0.9f, Light);
                        CreateEffect(MODEL_EFFECT_BROKEN_ICE0 + rand() % 3, EndPos, o->Angle, Light, 0);
                    }
                }
            }
            else
            {
                vec3_t vPos, vRelative;
                Vector(0.f, 0.f, 0.f, vRelative);
                if (o->CurrentAction == MONSTER01_DIE)
                {
                    float Scale = 3.5f;
                    Vector(1.f, 1.f, 1.f, o->Light);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_TAIL", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 53, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_TAIL_1", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 3, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_TAIL_2", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 53, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_SPAIN_1", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 3, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_SPAIN_2", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 53, Scale);
                    BoneManager::GetBonePosition(o, L"GIANT_MAMUD_BIP_SPAIN_3", vRelative, vPos);
                    CreateParticle(BITMAP_SMOKE, vPos, o->Angle, o->Light, 3, Scale);
                }
            }
            /*
        else
        if(o->CurrentAction == MONSTER01_WALK || o->CurrentAction == MONSTER01_RUN)
        {
            if(rand_fps_check(10)) {
                CreateParticle ( BITMAP_SMOKE+1, o->Position, o->Angle, Light );
            }
        }
        */
        }
        break;
        case MODEL_DARK_GIANT: {
        }
        break;
        case MODEL_DARK_COOLUTIN: {
            if (o->AnimationFrame >= 1.7f && o->AnimationFrame <= 2.0f)
            {
                switch (o->CurrentAction)
                {
                    case MONSTER01_ATTACK1: {
                        const float fSize = 1.0f;
                        vec3_t      vLight, vPos;
                        BMD*        b = &Models[o->Type];

                        Vector(0.4f, 0.6f, 1.0f, vLight);
                        b->TransformByObjectBone(vPos, o, 19);
                        CreateEffect(MODEL_1_STREAMBREATHFIRE, vPos, o->Angle, vLight, 0, 0, -1, 0, 0, 0, fSize, -1);
                    }
                    break;
                    case MONSTER01_ATTACK2: {
                        const float fSize = 1.0f;
                        vec3_t      vLight, vPos;
                        BMD*        b = &Models[o->Type];

                        Vector(0.0f, 0.9f, 0.1f, vLight);
                        b->TransformByObjectBone(vPos, o, 19);
                        CreateEffect(MODEL_1_STREAMBREATHFIRE, vPos, o->Angle, vLight, 0, 0, -1, 0, 0, 0, fSize, -1);
                    }
                    break;
                }  // switch(o->CurrentAction)
            }  // if( o->AnimationFrame >= 1.7f && o->AnimationFrame <= 2.0f )

            if (o->AnimationFrame <= 8.0f)
            {
                switch (o->CurrentAction)
                {
                    case MONSTER01_DIE: {
                        vec3_t vPos, vLight;

                        if (rand() % 3 != 0)
                        {
                            for (int i = 0; i < b->NumBones; ++i)
                            {
                                b->TransformByObjectBone(vPos, o, i);
                                if (rand_fps_check(5))
                                {
                                    Vector(0.0f, 1.f, 0.2f, vLight);
                                    CreateParticle(BITMAP_WATERFALL_5, vPos, o->Angle, vLight, 8, 2.0f);
                                }
                                if (rand_fps_check(5))
                                {
                                    Vector(0.1f, 1.f, 0.1f, vLight);
                                    CreateParticle(BITMAP_WATERFALL_3, vPos, o->Angle, vLight, 8, 2.5f);
                                }
                            }
                        }

                        if (rand_fps_check(3))
                        {
                            VectorCopy(o->Position, vPos);
                            vPos[0] += (float)(rand() % 200 - 100);
                            vPos[1] += (float)(rand() % 200 - 100);
                            Vector(1.0f, 1.f, 1.f, vLight);
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 1, 0.5f);
                            CreateParticle(BITMAP_SMOKE, vPos, o->Angle, vLight, 24, 1.25f);

                            VectorCopy(o->Position, vPos);
                            vPos[0] += (float)(rand() % 250 - 125);
                            vPos[1] += (float)(rand() % 250 - 125);
                            Vector(0.1f, 1.0f, 0.1f, vLight);
                            CreateEffect(BITMAP_CLOUD, vPos, o->Angle, vLight, 0, NULL, -1, 0, 0, 0, 1.0f);

                            Vector(1.0f, 1.0f, 1.0f, vLight);
                            vPos[2] += 50.f;
                            CreateParticle(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 5, 0.75f);
                        }
                    }  // case MONSTER01_DIE:
                    break;
                }  // switch(o->CurrentAction)
            }
        }
        break;
        case MODEL_DARK_IRON_KNIGHT: {
        }
        break;
    }

    return false;
}
