//////////////////////////////////////////////////////////////////////////
//  CSParts.cpp
//////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "UI/Legacy/UIManager.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Render/Effects/ZzzEffect.h"
#include "Render/Textures/ZzzTexture.h"
#include "Guild/GuildCache.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "CSParts.h"

#include <memory>

namespace
{
constexpr float kRenderableAlphaThreshold = 0.01f;
constexpr int   kDefaultBoneIndex         = 20;
constexpr int   kDefaultLifetimeTicks     = 30;
constexpr float kDefaultVelocity          = 0.5f;

constexpr bool IsValidModelIndex(int modelIndex)
{
    return (modelIndex >= 0) && (modelIndex < MAX_MODELS);
}

constexpr bool IsValidBoneIndex(int boneIndex)
{
    return (boneIndex >= 0) && (boneIndex < MAX_BONES);
}

constexpr bool IsValidGuildMarkIndex(int guildMarkIndex)
{
    return (guildMarkIndex >= 0) && (guildMarkIndex < MAX_MARKS);
}

void ResetMainParts(CHARACTER& character)
{
    delete static_cast<CSIPartsMDL*>(character.m_pParts);
    character.m_pParts = nullptr;
}

bool ShouldAssignWebzenPart(CHARACTER& character)
{
    const bool hasGmBuff  = g_isCharacterBuff((&character.Object), eBuff_GMEffect) != FALSE;
    const bool isOperator = (character.CtlCode == CTLCODE_20OPERATOR) || (character.CtlCode == CTLCODE_08OPERATOR);
    return hasGmBuff || isOperator;
}

bool ShouldHideCastleMarks(const CHARACTER& character)
{
    const bool isCastleMark =
        (character.EtcPart >= PARTS_ATTACK_TEAM_MARK) && (character.EtcPart <= PARTS_DEFENSE_KING_TEAM_MARK);
    return isCastleMark && !battleCastle::IsBattleCastleStart();
}

std::unique_ptr<CSIPartsMDL> CreatePartsByType(int etcPart)
{
    std::unique_ptr<CSIPartsMDL> newParts;
    switch (etcPart)
    {
        case PARTS_WEBZEN:
            newParts = std::make_unique<CSParts>(MODEL_WEBZEN_MARK, kDefaultBoneIndex, false, 70.f, -5.f, 0.f, 0.f,
                                                 0.f, 45.f);
            break;
        case PARTS_ATTACK_TEAM_MARK:
            newParts = std::make_unique<CSParts2D>(BITMAP_FORMATION_MARK, 0, kDefaultBoneIndex, 120.f, 0.f, 0.f);
            break;
        case PARTS_ATTACK_TEAM_MARK2:
            newParts = std::make_unique<CSParts2D>(BITMAP_FORMATION_MARK, 1, kDefaultBoneIndex, 120.f, 0.f, 0.f);
            break;
        case PARTS_ATTACK_TEAM_MARK3:
            newParts = std::make_unique<CSParts2D>(BITMAP_FORMATION_MARK, 2, kDefaultBoneIndex, 120.f, 0.f, 0.f);
            break;
        case PARTS_ATTACK_KING_TEAM_MARK:
            newParts = std::make_unique<CSParts2D>(BITMAP_FORMATION_MARK, 3, kDefaultBoneIndex, 120.f, 0.f, 0.f);
            break;
        case PARTS_ATTACK_KING_TEAM_MARK2:
            newParts = std::make_unique<CSParts2D>(BITMAP_FORMATION_MARK, 4, kDefaultBoneIndex, 120.f, 0.f, 0.f);
            break;
        case PARTS_ATTACK_KING_TEAM_MARK3:
            newParts = std::make_unique<CSParts2D>(BITMAP_FORMATION_MARK, 5, kDefaultBoneIndex, 120.f, 0.f, 0.f);
            break;
        case PARTS_DEFENSE_TEAM_MARK:
            newParts = std::make_unique<CSParts2D>(BITMAP_FORMATION_MARK, 6, kDefaultBoneIndex, 120.f, 0.f, 0.f);
            break;
        case PARTS_DEFENSE_KING_TEAM_MARK:
            newParts = std::make_unique<CSParts2D>(BITMAP_FORMATION_MARK, 7, kDefaultBoneIndex, 120.f, 0.f, 0.f);
            break;
        default:
            return nullptr;
    }

    newParts->SetEtcPart(etcPart);
    return newParts;
}

void InitializeCommonObjectState(OBJECT& object, int type, bool billboard)
{
    object.Type                = type;
    object.Live                = true;
    object.Visible             = false;
    object.LightEnable         = true;
    object.ContrastEnable      = false;
    object.AlphaEnable         = false;
    object.EnableBoneMatrix    = false;
    object.Owner               = nullptr;
    object.SubType             = 0;
    object.HiddenMesh          = -1;
    object.BlendMesh           = -1;
    object.BlendMeshLight      = 1.f;
    object.Scale               = 1.f;
    object.LifeTime            = kDefaultLifetimeTicks;
    object.Alpha               = 1.f;
    object.AlphaTarget         = 1.f;
    object.EnableShadow        = false;
    object.CurrentAction       = 0;
    object.PriorAction         = 0;
    object.PriorAnimationFrame = 0.f;
    object.AnimationFrame      = 0.f;
    object.Velocity            = kDefaultVelocity;
    object.bBillBoard          = billboard;

    g_CharacterClearBuff((&object));
    Vector(1.f, 1.f, 1.f, object.Light);
    Vector(0.f, 0.f, 0.f, object.HeadAngle);
}

bool CanProcessCharacterParts(CHARACTER* c)
{
    if (c == nullptr)
        return false;
    if (g_isCharacterBuff((&c->Object), eBuff_Cloaking))
        return false;
    return !ShouldHideCastleMarks(*c);
}
}  // namespace

void CreatePartsFactory(CHARACTER* c)
{
    if (c == nullptr)
        return;

    if (ShouldAssignWebzenPart(*c))
        c->EtcPart = PARTS_WEBZEN;

    if (c->m_pParts != nullptr)
    {
        const auto* activeParts = static_cast<const CSIPartsMDL*>(c->m_pParts);
        if (c->EtcPart == 0 || activeParts->GetEtcPart() != c->EtcPart)
            ResetMainParts(*c);
    }

    if (c->m_pParts == nullptr && c->EtcPart != 0)
    {
        if (auto newParts = CreatePartsByType(c->EtcPart))
            c->m_pParts = newParts.release();
    }
}

void StepParts(CHARACTER* c)
{
    if (!CanProcessCharacterParts(c))
        return;

    if (c->m_pTempParts != nullptr)
        static_cast<CSIPartsMDL*>(c->m_pTempParts)->IStep(c);

    if (c->m_pParts != nullptr)
        static_cast<CSIPartsMDL*>(c->m_pParts)->IStep(c);
}

void RenderParts(CHARACTER* c)
{
    if (!CanProcessCharacterParts(c))
        return;

    if (c->m_pTempParts != nullptr)
        static_cast<CSIPartsMDL*>(c->m_pTempParts)->IRender(c);

    if (c->m_pParts != nullptr)
        static_cast<CSIPartsMDL*>(c->m_pParts)->IRender(c);
}

void DeleteParts(CHARACTER* c)
{
    if (c == nullptr)
        return;

    // Preserve Blood Castle quest-item markers (EtcPart 1..3, which have m_pParts == nullptr);
    // clear all managed part types (> 3) or active m_pParts allocations.
    if (c->m_pParts != nullptr || c->EtcPart > 3)
        c->EtcPart = 0;
    ResetMainParts(*c);

    delete static_cast<CSIPartsMDL*>(c->m_pTempParts);
    c->m_pTempParts = nullptr;
}

CSParts::CSParts(int Type, int BoneNumber, bool bBillBoard, float x, float y, float z, float ax, float ay, float az)
{
    m_iBoneNumber = BoneNumber;
    m_vOffset[0]  = x;
    m_vOffset[1]  = y;
    m_vOffset[2]  = z;

    InitializeCommonObjectState(m_pObj, Type, bBillBoard);
    Vector(ax, ay, az, m_pObj.Angle);
}

void CSParts::IStep(CHARACTER* c)
{
    if (c == nullptr || m_pObj.Alpha < kRenderableAlphaThreshold)
        return;

    OBJECT* o = &c->Object;
    if (o->BoneTransform == nullptr || Models == nullptr)
        return;
    if (!IsValidModelIndex(o->Type) || !IsValidModelIndex(m_pObj.Type) || !IsValidBoneIndex(m_iBoneNumber))
        return;

    BMD*   b = &Models[o->Type];
    vec3_t Position;
    b->TransformPosition(o->BoneTransform[m_iBoneNumber], m_vOffset, Position, true);
    VectorCopy(Position, m_pObj.Position);
    if (!m_pObj.bBillBoard)
        VectorCopy(o->Angle, m_pObj.Angle);
    if (m_pObj.Type == MODEL_XMAS_EVENT_EARRING)
        m_pObj.Angle[2] -= o->HeadAngle[0];

    BMD* partModel           = &Models[m_pObj.Type];
    partModel->CurrentAction = m_pObj.CurrentAction;
    partModel->PlayAnimation(&m_pObj.AnimationFrame, &m_pObj.PriorAnimationFrame, &m_pObj.PriorAction,
                             m_pObj.Velocity, m_pObj.Position, m_pObj.Angle);
}

void CSParts::IRender(CHARACTER* c)
{
    if (c == nullptr || m_pObj.Alpha < kRenderableAlphaThreshold)
        return;

    OBJECT* o = &c->Object;
    if (o->BoneTransform == nullptr || Models == nullptr)
        return;
    if (!IsValidModelIndex(o->Type) || !IsValidModelIndex(m_pObj.Type) || !IsValidBoneIndex(m_iBoneNumber))
        return;

    OBJECT drawCopy = m_pObj;
    BMD*   b        = &Models[o->Type];
    b->TransformPosition(o->BoneTransform[m_iBoneNumber], m_vOffset, drawCopy.Position, true);
    if (!drawCopy.bBillBoard)
        VectorCopy(o->Angle, drawCopy.Angle);
    if (drawCopy.Type == MODEL_XMAS_EVENT_EARRING)
        drawCopy.Angle[2] -= o->HeadAngle[0];

    BMD* partModel           = &Models[drawCopy.Type];
    partModel->CurrentAction = drawCopy.CurrentAction;
    Vector(1.f, 1.f, 1.f, partModel->BodyLight);
    RenderObject(&drawCopy, true);
}

CSAnimationParts::CSAnimationParts(int Type, int BoneNumber, bool bBillBoard, float x, float y, float z, float ax,
                                   float ay, float az)
{
    m_iBoneNumber = BoneNumber;
    m_vOffset[0]  = x;
    m_vOffset[1]  = y;
    m_vOffset[2]  = z;

    InitializeCommonObjectState(m_pObj, Type, bBillBoard);
    Vector(ax, ay, az, m_pObj.Angle);
}

void CSAnimationParts::Animation(CHARACTER* c)
{
    if (c == nullptr || Models == nullptr || !IsValidModelIndex(m_pObj.Type))
        return;

    BMD* b           = &Models[m_pObj.Type];
    b->CurrentAction = m_pObj.CurrentAction;
    b->PlayAnimation(&m_pObj.AnimationFrame, &m_pObj.PriorAnimationFrame, &m_pObj.PriorAction, m_pObj.Velocity,
                     m_pObj.Position, m_pObj.Angle);
}

void CSAnimationParts::IStep(CHARACTER* c)
{
    if (c == nullptr || m_pObj.Alpha < kRenderableAlphaThreshold)
        return;

    OBJECT* o = &c->Object;
    if (o->BoneTransform == nullptr || Models == nullptr)
        return;
    if (!IsValidModelIndex(o->Type) || !IsValidModelIndex(m_pObj.Type) || !IsValidBoneIndex(m_iBoneNumber))
        return;

    BMD*   b = &Models[o->Type];
    vec3_t Position;
    b->TransformPosition(o->BoneTransform[m_iBoneNumber], m_vOffset, Position, true);
    VectorAdd(o->Position, Position, m_pObj.Position);
    if (!m_pObj.bBillBoard)
        VectorCopy(o->Angle, m_pObj.Angle);
    Animation(c);
}

void CSAnimationParts::IRender(CHARACTER* c)
{
    if (c == nullptr || m_pObj.Alpha < kRenderableAlphaThreshold)
        return;

    OBJECT* o = &c->Object;
    if (o->BoneTransform == nullptr || Models == nullptr)
        return;
    if (!IsValidModelIndex(o->Type) || !IsValidModelIndex(m_pObj.Type) || !IsValidBoneIndex(m_iBoneNumber))
        return;

    OBJECT drawCopy = m_pObj;
    BMD*   b        = &Models[o->Type];
    vec3_t Position;
    b->TransformPosition(o->BoneTransform[m_iBoneNumber], m_vOffset, Position, true);
    VectorAdd(o->Position, Position, drawCopy.Position);
    if (!drawCopy.bBillBoard)
        VectorCopy(o->Angle, drawCopy.Angle);

    Models[drawCopy.Type].CurrentAction = drawCopy.CurrentAction;
    RenderObject(&drawCopy, true);
}

CSParts2D::CSParts2D(int Type, int SubType, int BoneNumber, float x, float y, float z)
{
    m_iBoneNumber  = BoneNumber;
    m_vOffset[0]   = x;
    m_vOffset[1]   = y;
    m_vOffset[2]   = z;

    InitializeCommonObjectState(m_pObj, Type, true);
    m_pObj.SubType = SubType;
}

void CSParts2D::IStep(CHARACTER* c)
{
    if (c == nullptr || c->Object.BoneTransform == nullptr || Models == nullptr)
        return;

    OBJECT* o = &c->Object;
    if (!IsValidModelIndex(o->Type) || !IsValidBoneIndex(m_iBoneNumber))
        return;

    BMD*   b = &Models[o->Type];
    vec3_t Position;
    BYTE   bSubType = m_pObj.SubType;

    b->TransformPosition(o->BoneTransform[m_iBoneNumber], m_vOffset, Position, true);
    VectorCopy(o->Position, m_pObj.Position);
    m_pObj.Position[2] = Position[2];

    const bool isMarkType = (c->EtcPart == PARTS_ATTACK_TEAM_MARK || c->EtcPart == PARTS_ATTACK_TEAM_MARK2 ||
                             c->EtcPart == PARTS_ATTACK_TEAM_MARK3 || c->EtcPart == PARTS_DEFENSE_TEAM_MARK);

    if (isMarkType && c->GuildStatus == G_MASTER && IsValidGuildMarkIndex(c->GuildMarkIndex))
    {
        const bool sameUnionAndGuild =
            (wcscmp(GuildMark[c->GuildMarkIndex].UnionName, GuildMark[c->GuildMarkIndex].GuildName) == 0);
        const bool emptyUnionName = (wcscmp(GuildMark[c->GuildMarkIndex].UnionName, L"") == 0);
        if (sameUnionAndGuild || emptyUnionName)
            bSubType += (c->EtcPart == PARTS_DEFENSE_TEAM_MARK) ? 1 : 3;
    }

    CreateSprite(m_pObj.Type, m_pObj.Position, 1.f, m_pObj.Light, nullptr, 0, bSubType);
}

void CSParts2D::IRender(CHARACTER*)
{
    // 2D siege mark sprites are emitted in the 25 Hz fixed step and replayed across intermediate render frames.
}
