// w_BasePet.cpp: implementation of the BasePet class.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "w_BasePet.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Effects/EffectStep.h"

extern float EarthQuake;

PetObjectPtr PetObject::Make()
{
    PetObjectPtr ptr(new PetObject());
    ptr->Init();
    return ptr;
}

PetObject::PetObject()
    : m_moveType(eAction_Stand), m_oldMoveType(eAction_End), m_targetKey(-1), m_pOwner(NULL), m_itemType(-1)
{}

PetObject::~PetObject()
{
    Release();
}

void PetObject::Init()
{
    m_obj = new OBJECT();
}

void PetObject::SetScale(float scale)
{
    if (NULL == m_obj)
        return;

    m_obj->Scale = scale;
}

void PetObject::SetBlendMesh(int blendMesh)
{
    if (NULL == m_obj)
        return;

    m_obj->BlendMesh = blendMesh;
}

bool PetObject::Create(int itemType, int modelType, vec3_t Position, CHARACTER* Owner, int SubType, int LinkBone)
{
    if (!Owner || !m_obj || m_obj->Live)
        return FALSE;

    m_ownerLease = GameLogic::Pets::CharacterOwnerLease::Capture(Owner);
    if (!m_ownerLease.Resolve())
        return FALSE;

    m_birthMs = WorldTime;
    m_clock = {};
    m_clock.Advance(WorldTime, [](double) {});
    m_previousPose.reset();
    m_pOwner   = Owner;
    m_itemType = itemType;

    m_obj->Type             = modelType;
    m_obj->Live             = TRUE;
    m_obj->Visible          = FALSE;
    m_obj->LightEnable      = TRUE;
    m_obj->ContrastEnable   = FALSE;
    m_obj->AlphaEnable      = FALSE;
    m_obj->EnableBoneMatrix = FALSE;
    m_obj->Owner            = &m_pOwner->Object;
    m_obj->SubType          = SubType;
    m_obj->HiddenMesh       = -1;
    m_obj->BlendMesh        = -1;
    m_obj->BlendMeshLight   = 1.f;
    m_obj->Scale            = 0.7f;
    m_obj->LifeTime         = 30;
    m_obj->Alpha            = 0.f;
    m_obj->AlphaTarget      = 1.f;

    VectorCopy(Position, m_obj->Position);
    VectorCopy(m_obj->Owner->Angle, m_obj->Angle);
    Vector(3.f, 3.f, 3.f, m_obj->Light);

    m_obj->PriorAnimationFrame = 0.f;
    m_obj->AnimationFrame      = 0.f;
    m_obj->Velocity            = 0.5f;

    switch (m_obj->Type)
    {
        case MODEL_PET_SKELETON:
            m_obj->Position[1] += (60.0f * Owner->Object.Scale);
            break;
    }
    return TRUE;
}

void PetObject::Release()
{
    if (!m_obj)
        return;

    m_obj->Live = false;
    auto* owner = m_ownerLease.Resolve();
    for (const auto& [type, action] : m_actionMap)
        action->Release(m_obj, owner);

    m_actionMap.clear();
    m_speedMap.clear();
    delete m_obj;
    m_obj = nullptr;
    m_pOwner = nullptr;
}

void PetObject::Update(bool bForceRender)
{
    if (!m_obj || !m_obj->Live)
        return;

    auto* owner = m_ownerLease.Resolve();
    if (!owner || (SceneFlag == MAIN_SCENE && owner->Object.Kind != KIND_PLAYER))
    {
        m_obj->Live = false;
        m_obj->Owner = nullptr;
        m_pOwner = nullptr;
        return;
    }

    m_clock.Advance(WorldTime, [&](double stepTime) {
        m_previousPose.emplace(m_obj->Position, m_obj->Angle);
        // UpdatePets is a synchronous scene update. External animation helpers
        // must see the same reference tick as the pet's authored movement.
        Render::Effects::Step::ReferenceTime reference(FPS_ANIMATION_FACTOR, WorldTime, stepTime);
        const auto elapsedMs = std::max(0.0, stepTime - m_birthMs);
        Alpha(m_obj);
        UpdateModel(elapsedMs, bForceRender);
        UpdateMove(elapsedMs, bForceRender);
        UpdateSound(elapsedMs, bForceRender);
    });
}

void PetObject::Render(bool bForceRender)
{
    if (!m_obj || !m_obj->Live || !m_ownerLease.Resolve())
        return;

    const GameLogic::Pets::RenderPose latest(m_obj->Position, m_obj->Angle);
    const GameLogic::Pets::ScopedDrawPose drawPose(m_obj->Position, m_obj->Angle, m_previousPose.value_or(latest),
                                                    m_clock.Blend(WorldTime));
    m_obj->Visible = bForceRender || TestFrustrum2D(m_obj->Position[0] * 0.01f, m_obj->Position[1] * 0.01f, -20.f);
    if (!m_obj->Visible)
        return;

    const int state = g_isCharacterBuff(m_obj->Owner, eBuff_Cloaking) ? 10 : 0;
    RenderObject(m_obj, FALSE, 0, state);
    CreateEffect(std::max(0.0, WorldTime - m_birthMs), bForceRender);
}

bool PetObject::IsSameOwner(OBJECT* Owner)
{
    assert(Owner);

    return m_obj && m_ownerLease.Resolve() && Owner == m_obj->Owner;
}

bool PetObject::IsSameObject(OBJECT* Owner, int itemType)
{
    assert(Owner);

    return IsSameOwner(Owner) && itemType == m_itemType;
}

void PetObject::SetActions(ActionType type, std::weak_ptr<PetAction> action, float speed)
{
    auto shared = action.lock();
    if (!shared)
        return;

    if (auto instance = shared->NewInstance())
        shared = std::move(instance);

    m_actionMap.try_emplace(type, std::move(shared));
    m_speedMap.try_emplace(type, speed);
}

void PetObject::SetCommand(int targetKey, ActionType cmdType)
{
    m_targetKey = targetKey;
    m_moveType  = cmdType;
}

bool PetObject::UpdateMove(double tick, bool bForceRender)
{
    if (m_oldMoveType != m_moveType)
    {
        m_oldMoveType = m_moveType;

        auto iter2 = m_speedMap.find(m_moveType);
        if (iter2 == m_speedMap.end())
            return FALSE;

        m_obj->Velocity = (*iter2).second;
    }

    auto iter = m_actionMap.find(m_moveType);
    if (iter == m_actionMap.end())
    {
        m_moveType = eAction_Stand;
        return FALSE;
    }

    iter->second->Move(m_obj, m_pOwner, m_targetKey, tick, bForceRender);

    return TRUE;
}

bool PetObject::UpdateModel(double tick, bool bForceRender)
{
    auto iter = m_actionMap.find(m_moveType);
    if (iter == m_actionMap.end())
        return FALSE;

    iter->second->Model(m_obj, m_pOwner, m_targetKey, tick, bForceRender);

    BMD* b           = &Models[m_obj->Type];
    b->CurrentAction = m_obj->CurrentAction;
    b->PlayAnimation(&m_obj->AnimationFrame, &m_obj->PriorAnimationFrame, &m_obj->PriorAction, m_obj->Velocity,
                     m_obj->Position, m_obj->Angle);

    return TRUE;
}

bool PetObject::UpdateSound(double tick, bool bForceRender)
{
    auto iter = m_actionMap.find(m_moveType);
    if (iter == m_actionMap.end())
        return FALSE;

    iter->second->Sound(m_obj, m_pOwner, m_targetKey, tick, bForceRender);

    return TRUE;
}

bool PetObject::CreateEffect(double tick, bool bForceRender)
{
    auto iter = m_actionMap.find(m_moveType);
    if (iter == m_actionMap.end())
        return FALSE;

    iter->second->Effect(m_obj, m_pOwner, m_targetKey, tick, bForceRender);

    return TRUE;
}
