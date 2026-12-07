// Purpose: Crywolf creature weapon blur submission.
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

void M34CryWolf1st::MoveCryWolf1stBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    //CreateEffect ( MODEL_STONE2,o->Position,o->Angle,o->Light);
    vec3_t Angle, Position;
    float  Matrix[3][4];
    vec3_t p, p2, EndPos;
    vec3_t TempAngle;
    switch (o->Type)
    {
        case MODEL_SORAM: {
            vec3_t Light;
            Vector(1.0f, 1.0f, 1.0f, Light);

            /*
        Vector(0.0f,  0.0f, 0.0f, p);
        b->TransformPosition(o->BoneTransform[27],p,EndPos,true);
        CreateParticle(BITMAP_FIRE,EndPos,o->Angle,Light,0,2.0f);
*/

            if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                //				vec3_t StartPos;//, StartRelative;
                vec3_t EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                VectorCopy(o->Angle, TempAngle);
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 100.f, -150.f, EndRelative);

                    b->TransformPosition(BoneTransform[16], EndRelative, EndPos, false);

                    if (o->AnimationFrame > 5.0f && o->AnimationFrame < 7.0f)
                    {
                        CreateParticle(BITMAP_FIRE, EndPos, o->Angle, Light);
                        //						CreateParticle(BITMAP_BLUE_BLUR,EndPos, o->Angle, Light,1);
                    }

                    Vector(0.f, -150.f, 0.f, p);
                    AngleMatrix(o->Angle, Matrix);
                    VectorRotate(p, Matrix, Position);
                    VectorAdd(Position, o->Position, p2);

                    o->Angle[2] -= 18;  //

                    Vector((float)(rand() % 60 + 60 - 90), 0.f, (float)(rand() % 30 + 90), Angle);
                    VectorAdd(Angle, o->Angle, Angle);
                    VectorCopy(p2, Position);
                    //					Position[0] += rand()%20-10;
                    //					Position[1] += rand()%20-10;

                    /*
                                    b->TransformPosition(BoneTransform[39],StartRelative,StartPos,false);
                                    b->TransformPosition(BoneTransform[41],EndRelative,EndPos,false);
                                    CreateBlur(c,StartPos,EndPos,Light,3,true,24);

                                    b->TransformPosition(BoneTransform[43],StartRelative,StartPos,false);
                                    b->TransformPosition(BoneTransform[45],EndRelative,EndPos,false);
                                    CreateBlur(c,StartPos,EndPos,Light,3,true,25);
                */
                    fAnimationFrame += fSpeedPerFrame;
                }
                VectorCopy(TempAngle, o->Angle);
            }
        }
        break;
        case MODEL_SCOUT: {
            if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                vec3_t Light;
                Vector(1.0f, 1.0f, 1.0f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    //					Vector(0.f, 0.f, -60.f, StartRelative);
                    //					Vector(0.f, 0.f, -150.f, EndRelative);
                    Vector(20.f, 0.f, 0.f, StartRelative);
                    Vector(60.f, 0.f, 0.f, EndRelative);
                    //					Vector(20.f, 0.f, 0.f, StartRelative);
                    //					Vector(60.f, 0.f, 0.f, EndRelative);

                    b->TransformPosition(BoneTransform[12], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[16], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 3, true, 23);

                    b->TransformPosition(BoneTransform[20], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[24], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 3, true, 24);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_BALGASS: {
            if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                vec3_t Light;
                Vector(1.f, 1.f, 1.f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;

                VectorCopy(o->Angle, TempAngle);
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, -60.f, StartRelative);
                    Vector(0.f, 0.f, -150.f, EndRelative);
                    b->TransformPosition(BoneTransform[c->Weapon[0].LinkBone], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[c->Weapon[0].LinkBone], EndRelative, EndPos, false);

                    if (o->AnimationFrame > 3.5f && o->AnimationFrame < 4.5f)
                    {
                        CreateParticle(BITMAP_BLUE_BLUR, EndPos, o->Angle, Light, 0);
                    }
                    Vector(0.f, 0.f, 5.f, Light);
                    CreateBlur(c, StartPos, EndPos, Light, 3, true, 80);

                    /*
                                    Vector(0.f,-150.f,0.f,p);
                                    AngleMatrix(o->Angle,Matrix);
                                    VectorRotate(EndPos,Matrix,Position);
                                    VectorAdd(Position,o->Position,p2);
                //					o->Angle[2] -= 18;//
                                    Vector((float)(rand()%60+60-90),0.f,(float)(rand()%30+90),Angle);
                                    VectorAdd(Angle,o->Angle,Angle);
                                    VectorCopy(p2,Position);
                                    Position[0] += rand()%20-10;
                                    Position[1] += rand()%20-10;
                                    if(o->AnimationFrame > 3.5f && o->AnimationFrame < 4.5f)
                                    CreateJoint(BITMAP_JOINT_SPARK,Position,Position,Angle);
                */
                    fAnimationFrame += fSpeedPerFrame;
                }
                VectorCopy(TempAngle, o->Angle);
            }
        }
        break;

        case MODEL_DARK_ELF_1: {
            if ((o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(1.f, 1.f, 1.f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;

                if (o->CurrentAction == MONSTER01_ATTACK2 && (o->AnimationFrame > 4.5f && o->AnimationFrame < 5.0f))
                    CreateEffect(MODEL_DARK_ELF_SKILL, o->Position, o->Angle, o->Light, 2, o);

                VectorCopy(o->Angle, TempAngle);
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, -60.f, StartRelative);
                    Vector(0.f, 0.f, -150.f, EndRelative);
                    b->TransformPosition(BoneTransform[c->Weapon[0].LinkBone], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[c->Weapon[0].LinkBone], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 3, true, 80);

                    fAnimationFrame += fSpeedPerFrame;
                }
                VectorCopy(TempAngle, o->Angle);
            }
            else if (o->CurrentAction == MONSTER01_ATTACK3)
            {
                vec3_t Position, Light;
                BoneManager::GetBonePosition(o, L"Left_Hand", Position);

                Vector(0.2f, 0.2f, 0.7f, Light);
                CreateParticle(BITMAP_SMOKE, Position, o->Angle, Light, 27, 1.0f);
                Vector(0.3f, 0.3f, 0.4f, Light);
                CreateParticle(BITMAP_LIGHT + 1, Position, o->Angle, Light, 2, 0.8f);
                CreateParticle(BITMAP_LIGHT + 1, Position, o->Angle, Light, 2, 0.6f);
            }
        }
        break;
        case MODEL_DEATH_SPIRIT: {
            if ((o->CurrentAction == MONSTER01_ATTACK1 || o->CurrentAction == MONSTER01_ATTACK2))
            {
                vec3_t Light;
                Vector(0.2f, 1.f, 0.4f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;

                VectorCopy(o->Angle, TempAngle);
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 250.f, 0.f, StartRelative);
                    Vector(0.f, 0.f, 0.f, EndRelative);
                    b->TransformPosition(BoneTransform[27], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[27], EndRelative, EndPos, false);
                    CreateBlur(c, StartPos, EndPos, Light, 3, true, 80);

                    fAnimationFrame += fSpeedPerFrame;
                }
                VectorCopy(TempAngle, o->Angle);

                if (o->AnimationFrame > 4.5f && o->AnimationFrame < 5.0f && c->TargetCharacter >= 0 &&
                    c->TargetCharacter < MAX_CHARACTERS_CLIENT)
                {
                    CHARACTER* tc    = &CharactersClient[c->TargetCharacter];
                    OBJECT*    to    = &tc->Object;
                    vec3_t     Angle = {0.f, 0.f, o->Angle[2]};
                    vec3_t     Pos   = {0.f, 0.f, (to->BoundingBoxMax[2] / 1.f)};

                    Vector(80.f, 0.f, 20.f, p);
                    b->TransformPosition(o->BoneTransform[0], p, Position, true);
                    Position[2] += 50.0f;
                    Angle[2] = o->Angle[2] + 90;
                    CreateEffect(MODEL_DEATH_SPI_SKILL, Position, Angle, Pos, 0, to);
                    CreateEffect(MODEL_DEATH_SPI_SKILL, Position, Angle, Pos, 1, to);
                    Angle[2] = o->Angle[2] - 90;
                    CreateEffect(MODEL_DEATH_SPI_SKILL, Position, Angle, Pos, 0, to);
                    CreateEffect(MODEL_DEATH_SPI_SKILL, Position, Angle, Pos, 1, to);
                }
            }
        }
        break;
        case MODEL_WEREWOLF_HERO: {
            if (o->CurrentAction == MONSTER01_ATTACK2)
            {
                vec3_t Light;
                Vector(1.f, 1.f, 1.f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, -90.f, StartRelative);
                    Vector(0.f, 0.f, 0.f, EndRelative);
                    b->TransformPosition(BoneTransform[80], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[80], EndRelative, EndPos, false);

                    CreateBlur(c, StartPos, EndPos, Light, 3, true, 80);

                    Vector(0.f, 0.f, 90.f, StartRelative);
                    Vector(0.f, 0.f, 0.f, EndRelative);
                    b->TransformPosition(BoneTransform[82], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[82], EndRelative, EndPos, false);

                    CreateBlur(c, StartPos, EndPos, Light, 3, true, 84);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
        case MODEL_SOLAM: {
            if (o->CurrentAction == MONSTER01_ATTACK1)
            {
                vec3_t Light;
                Vector(1.f, 1.f, 1.f, Light);

                vec3_t StartPos, StartRelative;
                vec3_t EndPos, EndRelative;

                float fActionSpeed = b->Actions[o->CurrentAction].PlaySpeed * static_cast<float>(FPS_ANIMATION_FACTOR);
                float fSpeedPerFrame  = fActionSpeed / 10.f;
                float fAnimationFrame = o->AnimationFrame - fActionSpeed;
                for (int i = 0; i < 10; i++)
                {
                    b->Animation(BoneTransform, fAnimationFrame, o->PriorAnimationFrame, o->PriorAction, o->Angle,
                                 o->HeadAngle);

                    Vector(0.f, 0.f, 120.f, StartRelative);
                    Vector(0.f, 0.f, 0.f, EndRelative);
                    b->TransformPosition(BoneTransform[25], StartRelative, StartPos, false);
                    b->TransformPosition(BoneTransform[25], EndRelative, EndPos, false);

                    CreateBlur(c, StartPos, EndPos, Light, 3, true, 25);

                    fAnimationFrame += fSpeedPerFrame;
                }
            }
        }
        break;
    }
}
