#include "stdafx.h"

namespace
{
BMD              g_modelStorage[MAX_MODELS];
CSPartsStubState g_stubState;
}  // namespace

BMD*   Models = g_modelStorage;
MARK_t GuildMark[MAX_MARKS];

CSPartsStubState& GetCSPartsStubState()
{
    return g_stubState;
}

void ResetCSPartsStubEnvironment()
{
    g_stubState = CSPartsStubState{};
    Models      = g_modelStorage;
    for (int i = 0; i < MAX_MODELS; ++i)
        g_modelStorage[i] = BMD{};
    for (int i = 0; i < MAX_MARKS; ++i)
        GuildMark[i] = MARK_t{};
}

void BMD::TransformPosition(float (*Matrix)[4], vec3_t Position, vec3_t WorldPosition, bool /*Translate*/)
{
    ++g_stubState.transformCalls;
    g_stubState.lastTransformModelIdx = static_cast<int>(this - g_modelStorage);
    WorldPosition[0]                  = Position[0] + Matrix[0][3];
    WorldPosition[1]                  = Position[1] + Matrix[1][3];
    WorldPosition[2]                  = Position[2] + Matrix[2][3];
}

bool BMD::PlayAnimation(float* /*AnimationFrame*/, float* /*PriorAnimationFrame*/, unsigned short* /*PriorAction*/,
                        float /*Speed*/, vec3_t /*Origin*/, vec3_t /*Angle*/)
{
    ++g_stubState.playAnimationCalls;
    g_stubState.lastAnimModelIdx = static_cast<int>(this - g_modelStorage);
    return true;
}

BOOL g_isCharacterBuff(OBJECT* o, int buff)
{
    if (o == nullptr)
        return FALSE;
    if (buff == eBuff_GMEffect)
        return o->HasGmBuff ? TRUE : FALSE;
    if (buff == eBuff_Cloaking)
        return o->HasCloakingBuff ? TRUE : FALSE;
    return FALSE;
}

void g_CharacterClearBuff(OBJECT* o)
{
    if (o == nullptr)
        return;
    o->HasGmBuff       = false;
    o->HasCloakingBuff = false;
}

void RenderObject(OBJECT* o, bool /*Translate*/, int /*Select*/, int /*ExtraMon*/)
{
    ++g_stubState.renderObjectCalls;
    g_stubState.lastRenderObjectType = (o != nullptr) ? o->Type : -1;
}

int CreateSprite(int Type, vec3_t Position, float /*Scale*/, vec3_t /*Light*/, OBJECT* /*Owner*/, float /*Rotation*/,
                 int SubType)
{
    ++g_stubState.createSpriteCalls;
    g_stubState.lastSpriteType    = Type;
    g_stubState.lastSpriteSubType = SubType;
    VectorCopy(Position, g_stubState.lastSpritePosition);
    return 0;
}

namespace battleCastle
{
bool IsBattleCastleStart()
{
    return g_stubState.battleCastleStarted;
}
}  // namespace battleCastle
