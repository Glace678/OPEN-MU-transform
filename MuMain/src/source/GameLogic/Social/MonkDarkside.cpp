// Purpose: Manage Darkside target lifetimes and fixed-step afterimages.
// Entry points: Darkside animation dispatch and dummy pose sampling.
// Collaborators: CMonkSystem, character models and world effects.
// Invariant: Keep legacy skill and item values unchanged unless explicitly sampled.
#include "stdafx.h"

#include "GameLogic/Social/MonkSystem.h"
#include "Render/Effects/ZzzEffect.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Terrain/ZzzLodTerrain.h"

#include "Data/DataHandler/LoadData.h"
#include "Character/CharacterManager.h"
#include "Audio/DSPlaySound.h"
#include "GameLogic/Skills/SkillManager.h"
#include "World/MapInfra/MapManager.h"
#include "Network/Server/WSclient.h"
#include "Engine/Object/ZzzInterface.h"

void CMonkSystem::SetDarksideTargetIndex(WORD* _pTargetIndex, ActionSkillType skill)
{
    if (_pTargetIndex == nullptr)
    {
        return;
    }

    InitDarksideTarget();

    for (int i = 0; i < DARKSIDE_TARGET_MAX; ++i)
    {
        m_DarksideIndex.push_back(_pTargetIndex[i]);
        if (_pTargetIndex[i] != DS_TARGET_NONE)
        {
            m_DarkTargetIndex.push_back(GameLogic::Pets::CaptureCharacter(FindCharacterIndex(_pTargetIndex[i])));
            m_nDarksideEffectTotal++;
            m_fDistanceFrame     = 0;
            m_fDistanceNextFrame = 0;
            m_bDarkSideEffOnce   = false;
            m_bDarkSideEffOnce2  = false;
        }
    }

    if (!m_nDarksideEffectTotal)
    {
        SendRequestMagic(skill, HeroKey);
    }
    else
    {
        PlayBuffer(SOUND_RAGESKILL_DARKSIDE_ATTACK);
    }
}

int CMonkSystem::GetDarksideTargetIndex(int _nIndex)
{
    if (_nIndex < 0 || _nIndex >= (int)m_DarkTargetIndex.size())
    {
        return -1;
    }

    const auto lease = m_DarkTargetIndex[_nIndex];
    return GameLogic::Pets::ResolveLivingCharacter(lease) ? lease.Index() : -1;
}

int CMonkSystem::GetDarksideCnt()
{
    return m_nDarksideCnt;
}

void CMonkSystem::SetDarksideCnt()
{
    m_nDarksideCnt++;
}

bool CMonkSystem::SendDarksideAtt(OBJECT* _pObj)
{
    if (_pObj == NULL)
        return false;

    if (m_nDarksideCnt < 0 || m_nDarksideCnt >= DARKSIDE_TARGET_MAX)
    {
        InitDarksideTarget();
        return false;
    }

    if (m_nDarksideCnt >= static_cast<int>(m_DarksideIndex.size()))
    {
        return false;
    }

    int _DarksideTargetIndex = m_DarksideIndex[m_nDarksideCnt];

    if (_DarksideTargetIndex == DS_TARGET_NONE)
    {
        return false;
    }

    // SendRequestMagic(AT_SKILL_DARKSIDE, _DarksideTargetIndex);
    m_nDarksideCnt++;
    return true;
}

void CMonkSystem::InitDarksideTarget()
{
    m_nDarksideCnt          = 0;
    m_nDarksideEffectTotal  = 0;
    m_nDarksideEffectAttCnt = 0;
    m_fOtherAniFrame        = 0.1f;
    m_fDistanceFrame        = 0;
    m_fDistanceNextFrame    = 0;
    m_bDarkSideEffOnce      = false;
    m_bDarkSideEffOnce2     = false;

    m_DarksideIndex.clear();
    m_DarkTargetIndex.clear();
    m_darksideClock = {};
    m_darksideClock.Advance(WorldTime, [](double) {});
    InitDummyCal();
}

int CMonkSystem::GetDarksideEffectTotal()
{
    return m_nDarksideEffectTotal;
}

bool CMonkSystem::CalculateDarksideTrans(OBJECT* _pObj, vec3_t _vPos, float _fAni, float _fNextAni)
{
    vec3_t _StartPos, _TargetPos;
    vec3_t _DirectionVec;
    float  _Distance     = _fAni * _fAni * 0.05f;
    float  _NextDistance = _fNextAni * _fNextAni * 0.05f;

    VectorCopy(_pObj->Position, _StartPos);
    VectorCopy(_vPos, _TargetPos);
    VectorSubtract(_TargetPos, _StartPos, _DirectionVec);
    VectorNormalize(_DirectionVec);
    VectorScale(_DirectionVec, _Distance, _DirectionVec);
    VectorAdd(_pObj->Position, _DirectionVec, _pObj->Position);

    vec3_t vAngle;
    VectorCopy(_pObj->Angle, vAngle);
    vAngle[2] = CreateAngle2D(_StartPos, _TargetPos);
    VectorCopy(vAngle, _pObj->Angle);

    if (_fNextAni)
    {
        vec3_t _NextStartPos;
        VectorCopy(_StartPos, _NextStartPos);
        VectorCopy(_vPos, _TargetPos);
        VectorSubtract(_TargetPos, _NextStartPos, _DirectionVec);
        VectorNormalize(_DirectionVec);
        VectorScale(_DirectionVec, _NextDistance, _DirectionVec);
        VectorAdd(_NextStartPos, _DirectionVec, _NextStartPos);

        VectorSubtract(_StartPos, _TargetPos, _TargetPos);
        float fTargetLen = VectorLength(_TargetPos);

        VectorSubtract(_StartPos, _NextStartPos, _NextStartPos);
        float fNextLen = VectorLength(_NextStartPos);

        VectorCopy(_pObj->Position, _NextStartPos);
        VectorSubtract(_StartPos, _NextStartPos, _NextStartPos);
        float fObjLen = VectorLength(_NextStartPos);

        if (fTargetLen > fObjLen)
        {
            if (fTargetLen < fNextLen)
            {
                m_bDarkSideEffOnce = true;
                return true;
            }
        }
    }
    return false;
}

struct CMonkSystem::DarksideDraw
{
    CHARACTER& actor;
    PART_t& part;
    bool translate;
    int select;
    vec3_t targetPosition{};

    void Draw() const
    {
        auto* object = &actor.Object;
        Calc_ObjectAnimation(object, translate, select);
        RenderPartObject(object, part.Type, &part, actor.Light, object->Alpha, part.Level, part.ExcellentFlags,
                         part.AncientDiscriminator, false, false, translate, select);
    }
};

void CMonkSystem::AdvanceDarksideTarget(int referenceTicks)
{
    if (referenceTicks <= 0 || GetDarksideCnt() <= m_nDarksideEffectAttCnt)
        return;

    ++m_nDarksideEffectAttCnt;
    m_fOtherAniFrame = 0.1f;
    m_fDistanceFrame = 0.0f;
    m_fDistanceNextFrame = 0.0f;
    m_bDarkSideEffOnce = false;
    m_bDarkSideEffOnce2 = false;
}

void CMonkSystem::RenderDarksideDash(DarksideDraw& draw, int referenceTicks)
{
    if (GetDarksideEffectTotal() <= m_nDarksideEffectAttCnt)
        return;

    const int targetIndex = GetDarksideTargetIndex(m_nDarksideEffectAttCnt);
    if (targetIndex < 0)
    {
        AdvanceDarksideTarget(referenceTicks);
        return;
    }

    auto& object = draw.actor.Object;
    VectorCopy(CharactersClient[targetIndex].Object.Position, draw.targetPosition);
    m_fOtherAniFrame = static_cast<float>(draw.actor.AttackTime + 1) * 0.1f * 2.0f;
    if (m_fOtherAniFrame >= 2.0f)
        m_fOtherAniFrame = 1.9f;
    m_fDistanceFrame += static_cast<float>(referenceTicks);
    m_fDistanceNextFrame = m_fDistanceFrame + 1.0f;
    VectorCopy(object.Position, object.StartPosition);
    CalculateDarksideTrans(&object, draw.targetPosition, m_fDistanceFrame, m_fDistanceNextFrame);

    if (referenceTicks > 0)
    {
        vec3_t delta = {
            object.Position[0] - object.StartPosition[0],
            object.Position[1] - object.StartPosition[1],
            object.Position[2] - object.StartPosition[2],
        };
        vec3_t white{1.0f, 1.0f, 1.0f};
        if (VectorLength(delta) > 30.0f && !m_bDarkSideEffOnce2)
        {
            vec3_t angle{90.0f, 0.0f, object.Angle[2] - 180.0f};
            CreateEffect(MODEL_SHOCKWAVE01, object.Position, angle, white, 3, &object, -1, 0, 0, 0, 0.8f);
            m_bDarkSideEffOnce2 = true;
        }
        if (m_bDarkSideEffOnce)
        {
            CreateParticle(BITMAP_DAMAGE2, draw.targetPosition, object.Angle, white, 0, 1.0f);
            m_bDarkSideEffOnce = false;
        }
    }

    AdvanceDarksideTarget(referenceTicks);
    object.AnimationFrame = m_fOtherAniFrame;
    object.CurrentAction = PLAYER_SKILL_DARKSIDE_ATTACK;
    draw.Draw();
}

void CMonkSystem::DrawDarksideAfterimages(DarksideDraw& draw, float originalFrame, bool stepped)
{
    if (m_nDarksideCnt <= 0)
        return;

    auto& object = draw.actor.Object;
    const int targetIndex = GetDarksideTargetIndex(m_nDarksideEffectAttCnt);
    if (targetIndex >= 0 && stepped && originalFrame > m_nDummyIndex * 2 && m_nDummyIndex < 5)
    {
        VectorCopy(CharactersClient[targetIndex].Object.Position, draw.targetPosition);
        VectorCopy(draw.targetPosition, object.Position);
        SetTargetedDummy(object.Position, draw.targetPosition, m_nDummyIndex,
                         m_DarkTargetIndex[m_nDarksideEffectAttCnt]);
        m_fDummyAniFrame = 0.0f;
        ++m_nDummyIndex;
    }

    const bool changed = object.Kind == KIND_PLAYER && object.Type == MODEL_PLAYER &&
        (object.SubType == MODEL_SKELETON_CHANGED || object.SubType == MODEL_PANDA ||
         object.SubType == MODEL_SKELETON_PCBANG || object.SubType == MODEL_HALLOWEEN ||
         object.SubType == MODEL_XMAS_EVENT_CHANGE_GIRL || object.SubType == MODEL_SKELETON1);

    for (int index = 0; index < m_nDummyIndex; ++index)
    {
        const auto slot = m_tmDummyUnit.find(index);
        if (slot == m_tmDummyUnit.end())
            continue;

        auto& dummy = slot->second;
        if (dummy.TargetIsCurrent() && dummy.IsDistance())
            DrawDarksideAfterimage(draw, dummy, changed, stepped);
    }
}

void CMonkSystem::DrawDarksideAfterimage(DarksideDraw& draw, CDummyUnit& dummy, bool changed, bool stepped)
{
    auto& object = draw.actor.Object;
    dummy.CalDummyPosition(object.Position, m_fDummyAniFrame, changed);
    VectorCopy(dummy.GetStartPosition(), object.StartPosition);

    object.Alpha = dummy.GetAlpha();
    object.Angle[2] = CreateAngle2D(object.StartPosition, object.Position);
    const int effectFrame = static_cast<int>(m_fDummyAniFrame * 10.0f);
    if (stepped && effectFrame == 15)
    {
        vec3_t light{0.2f, 0.2f, 0.2f};
        vec3_t angle{90.0f, 0.0f, object.Angle[2] - 180.0f};
        CreateEffect(MODEL_SHOCKWAVE01, object.Position, angle, light, 4, &object, -1, 0, 0, 0, 0.8f);
    }
    if (stepped && effectFrame == 10 && GetDarksideTargetIndex(m_nDarksideEffectAttCnt) >= 0)
    {
        vec3_t light{1.0f, 1.0f, 1.0f};
        CreateParticle(BITMAP_DAMAGE2, draw.targetPosition, object.Angle, light, 0, 1.0f);
    }

    object.AnimationFrame = m_fDummyAniFrame;
    object.CurrentAction = PLAYER_SKILL_DARKSIDE_ATTACK;
    draw.Draw();
}

void CMonkSystem::DarksideRendering(CHARACTER* actor, PART_t* part, bool translate, int select)
{
    if (!actor || !part)
        return;

    DarksideDraw draw{*actor, *part, translate, select};
    if (actor != Hero)
    {
        draw.Draw();
        return;
    }

    int referenceTicks = 0;
    m_darksideClock.Advance(WorldTime, [&](double) { ++referenceTicks; });
    auto& object = actor->Object;
    const float originalFrame = object.AnimationFrame;
    const float originalAlpha = object.Alpha;
    const auto originalAction = object.CurrentAction;
    const GameLogic::Pets::RenderPose originalPose(object.Position, object.Angle);
    vec3_t originalStart;
    VectorCopy(object.StartPosition, originalStart);
    VectorCopy(object.Position, draw.targetPosition);

    RenderDarksideDash(draw, referenceTicks);
    DrawDarksideAfterimages(draw, originalFrame, referenceTicks > 0);

    object.Alpha = originalAlpha;
    object.CurrentAction = originalAction;
    object.AnimationFrame = originalFrame;
    originalPose.Write(object.Position, object.Angle);
    VectorCopy(originalStart, object.StartPosition);
    draw.Draw();
}

void CMonkSystem::InitDummyCal()
{
    // clear() is the reset for the std::map; the memset below it was dead code
    // (size() is already 0) and would have been undefined behaviour over a
    // non-trivial map had it ever run on a populated one. DestroyDummy() does
    // the same with clear() alone.
    m_tmDummyUnit.clear();
    m_nDummyIndex = 0;
}

void CMonkSystem::DestroyDummy()
{
    m_tmDummyUnit.clear();
}

void CMonkSystem::SetDummy(vec3_t pos, vec3_t target, int dummyindex)
{
    SetTargetedDummy(pos, target, dummyindex, {});
}

void CMonkSystem::SetTargetedDummy(vec3_t pos, vec3_t target, int dummyindex, GameLogic::Entity::SlotLease lease)
{
    float  Matrix[3][4];
    vec3_t vAngle, tempPos, outPos, vRangePos;
    VectorCopy(pos, tempPos);
    Vector(150.0f, 150.0f, 0.0f, vRangePos);
    Vector(0.0f, 0.0f, 60.0f * dummyindex, vAngle);
    AngleMatrix(vAngle, Matrix);
    VectorRotate(vRangePos, Matrix, outPos);
    VectorAdd(pos, outPos, pos);
    pos[2] = tempPos[2];

    m_CDummyUnit.Init(pos, target);
    m_CDummyUnit.TrackTarget(lease);
    m_tmDummyUnit.insert(tm_DummyUnit::value_type(dummyindex, m_CDummyUnit));
}

bool CMonkSystem::IsDummyRender(vec3_t vOutPos, vec3_t Target, float& pAni, int DummyIndex, bool Change)
{
    auto iter = m_tmDummyUnit.find(DummyIndex);

    if (iter == m_tmDummyUnit.end())
        return false;

    CDummyUnit* pDummy = &iter->second;

    if (pDummy->TargetIsCurrent() && pDummy->IsDistance())
    {
        pDummy->CalDummyPosition(vOutPos, pAni, Change);
        return true;
    }

    return false;
}

CDummyUnit::CDummyUnit()
{
    Init();
}

CDummyUnit::~CDummyUnit()
{
    Destroy();
}

void CDummyUnit::Init(vec3_t Pos, vec3_t Target)
{
    GameLogic::Social::MonkDummyMotion::Point start{}, target{};
    if (Pos)
        std::copy_n(Pos, 3, start.begin());
    if (Target)
        std::copy_n(Target, 3, target.begin());
    m_motion.Start(start, target, WorldTime);
    m_target = {};
}

void CDummyUnit::Destroy()
{
    m_motion.ResetAnimation();
}

bool CDummyUnit::TargetIsCurrent() const
{
    return !m_target.Captured() || GameLogic::Pets::ResolveLivingCharacter(m_target) != nullptr;
}

bool CDummyUnit::IsDistance()
{
    return m_motion.WithinTravelLimit();
}

vec_t* CDummyUnit::GetPosition()
{
    return m_motion.Position().data();
}

vec_t* CDummyUnit::GetStartPosition()
{
    return m_motion.StartPosition().data();
}

float CDummyUnit::GetAniFrame()
{
    return m_motion.Animation();
}

float CDummyUnit::GetAlpha()
{
    return m_motion.Alpha();
}

void CDummyUnit::CalDummyPosition(vec3_t output, float& animation, bool changedModel)
{
    const bool rescale = gMapManager.InChaosCastle() || changedModel;
    m_motion.Advance(WorldTime, rescale);
    animation = m_motion.Animation(rescale);
    std::copy(m_motion.Position().begin(), m_motion.Position().end(), output);
}
