// 职责：管理坐骑槽位、所有者生存期和飞行跟随。
// 不变量：模拟与显示位姿分开；物种规则和调用顺序保持 25 Hz 基准。
#include "stdafx.h"
#include "Engine/Object/WorldInstanceStamps.h"
#include "GOBoidInternal.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Textures/ZzzTexture.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "GameLogic/Events/Cinematic/CDirection.h"
#include "Audio/DSPlaySound.h"
#include "World/MapInfra/MapManager.h"
#include "Scenes/MainScene.h"

namespace mu::boid
{
namespace
{
bool HasActiveMountOwner(const OBJECT* mount)
{
    if (mount->Owner == nullptr)
        return false;
    const bool isDoppelgangerMap =
        gMapManager.WorldActive >= WD_65DOPPLEGANGER1 && gMapManager.WorldActive <= WD_68DOPPLEGANGER4;
    return SceneFlag != MAIN_SCENE || isDoppelgangerMap || (mount->Owner->Live && mount->Owner->Kind == KIND_PLAYER);
}

void FollowMountOwner(OBJECT* o, OBJECT* owner)
{
    constexpr float FlyRange = 150.f;
    const auto& TargetPosition = owner->Position;
    vec3_t Range;
    VectorSubtract(TargetPosition, o->Position, Range);
    float Distance = Range[0] * Range[0] + Range[1] * Range[1];
    if (Distance >= FlyRange * FlyRange)
    {
        float Angle = CreateAngle(o->Position[0], o->Position[1], TargetPosition[0], TargetPosition[1]);
        o->Angle[2] = TurnAngle2(o->Angle[2], Angle, 20.f);
    }
    AngleMatrix(o->Angle, o->Matrix);
    vec3_t Direction;
    VectorRotate(o->Direction, o->Matrix, Direction);
    VectorAddScaled(o->Position, Direction, o->Position, 1.f);
    o->Position[2] += (float)(SimRandom() % 16 - 8);
    if (SimChance(32))
    {
        float Speed = 0;
        if (Distance >= FlyRange * FlyRange)
            Speed = -(float)(SimRandom() % 64 + 128) * 0.1f;
        else
        {
            Speed       = -(float)(SimRandom() % 64 + 16) * 0.1f;
            o->Angle[2] = (float)(SimRandom() % 360);
        }
        o->Direction[0] = 0.f;
        o->Direction[1] = Speed;
        o->Direction[2] = (float)(SimRandom() % 64 - 32) * 0.1f;
    }
    if (o->Position[2] < owner->Position[2] + 100.f)
        o->Direction[2] += 1.5f;
    if (o->Position[2] > owner->Position[2] + 200.f)
        o->Direction[2] -= 1.5f;
}

}  // namespace

bool StepMount(OBJECT* o, bool force)
{
    if (!o || !o->Live)
        return true;
    if (!HasActiveMountOwner(o))
    {
        o->Live = false;
        return true;
    }

    OBJECT* owner = o->Owner;
    Alpha(o);
    BMD* model = &Models[o->Type];
    UpdateMountAction(o, owner, model, force);
    model->CurrentAction = o->CurrentAction;
    model->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction,
                         o->Velocity, o->Position, o->Angle);

    if (o->Type == MODEL_HELPER || o->Type == MODEL_IMP)
        FollowMountOwner(o, owner);
    return true;
}
}

void DeleteMount(OBJECT* Owner)
{
    for (int i = 0; i < MAX_MOUNTS; i++)
    {
        OBJECT* o = &Mounts[i];
        if (o->Live && o->Owner == Owner)
        {
            o->Live = false;
            mu::boid::InvalidateMountPose(o);
        }
    }
}

bool IsMount(ITEM* pItem)
{
    if (pItem == NULL)
    {
        return false;
    }

    if (pItem->Type == ITEM_GUARDIAN_ANGEL || pItem->Type == ITEM_IMP || pItem->Type == ITEM_HORN_OF_UNIRIA ||
        pItem->Type == ITEM_HORN_OF_DINORANT || pItem->Type == ITEM_DARK_HORSE_ITEM ||
        pItem->Type == ITEM_DARK_RAVEN_ITEM || pItem->Type == ITEM_HORN_OF_FENRIR)
    {
        return true;
    }

    return false;
}

bool CreateMountSub(int Type, vec3_t Position, OBJECT* Owner, OBJECT* o, int SubType, int LinkBone)
{
    if (gMapManager.InChaosCastle() == true)
    {
        return false;
    }

    if (o->Live)
        return true;

    mu::boid::InvalidateMountPose(o);
    o->Initialize();
    o->LastHorseWaveEffect = 0.0f;
    o->Type             = Type;
    Engine::WorldInstances::Slots<Engine::WorldInstances::Family::Mount, MAX_MOUNTS>::Birth(Mounts, o);
    o->Live             = true;
    o->Visible          = false;
    o->LightEnable      = true;
    o->ContrastEnable   = false;
    o->AlphaEnable      = false;
    o->EnableBoneMatrix = false;
    o->Owner            = Owner;
    o->SubType          = SubType;
    o->HiddenMesh       = -1;
    o->BlendMesh        = -1;
    o->BlendMeshLight   = 1.f;
    o->Scale            = 0.7f;
    o->LifeTime         = 30;
    o->Alpha            = 0.f;
    o->AlphaTarget      = 1.f;
    VectorCopy(Position, o->Position);
    VectorCopy(Owner->Angle, o->Angle);
    Vector(3.f, 3.f, 3.f, o->Light);

    //int AnimationFrame = Models[o->Type].NumAnimationKeys[Models[o->Type].CurrentAction];
    o->PriorAnimationFrame = 0.f;
    o->AnimationFrame      = 0.f;
    o->Velocity            = 0.5f;
    switch (o->Type)
    {
        case MODEL_FENRIR_BLACK:
        case MODEL_FENRIR_BLUE:
        case MODEL_FENRIR_RED:
        case MODEL_FENRIR_GOLD:
            o->Scale = 0.9f;
            break;
        case MODEL_DARK_HORSE:
            o->Scale = 1.f;
            break;
        case MODEL_PEGASUS:
        case MODEL_UNICON:
            o->Scale = 0.9f;
            break;
        case MODEL_HELPER:
            o->BlendMesh = 1;
            Vector(Owner->Position[0] + (float)(rand() % 512 - 256),
                   Owner->Position[1] + (float)(rand() % 512 - 256),
                   Owner->Position[2] + (float)(rand() % 128 + 128), o->Position);
            break;
        case MODEL_IMP:
            Vector(Owner->Position[0] + (float)(rand() % 128 - 64), Owner->Position[1] + (float)(rand() % 128 - 64),
                   Owner->Position[2], o->Position);
            o->Position[2] = RequestTerrainHeight(o->Position[0], o->Position[1]) + (float)(rand() % 100);
            break;
    }

    return false;
}

void CreateMount(int Type, vec3_t Position, OBJECT* Owner, int SubType, int LinkBone)
{
    if (gMapManager.InChaosCastle() == true)
        return;

    if (Owner->Type != MODEL_PLAYER && Type != MODEL_HELPER)
        return;

    for (int i = 0; i < MAX_MOUNTS; i++)
    {
        OBJECT* o = &Mounts[i];
        if (CreateMountSub(Type, Position, Owner, o, SubType, LinkBone) == FALSE)
        {
            // False means, it has been successful ...
            return;
        }
    }
}
