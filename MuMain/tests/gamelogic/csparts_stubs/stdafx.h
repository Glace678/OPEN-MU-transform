// Test-only stub stdafx.h for compiling the real MuMain/src/source/Character/CSParts.cpp
// and CSParts.h in a headless doctest regression suite without OpenGL/SDL dependencies.
#pragma once

#include <cstdint>
#include <cstring>
#include <cwchar>

using BYTE = unsigned char;
using BOOL = int;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

using vec3_t  = float[3];
using vec34_t = float[3][4];

inline void Vector(float a, float b, float c, vec3_t out)
{
    out[0] = a;
    out[1] = b;
    out[2] = c;
}

inline void VectorCopy(const vec3_t src, vec3_t dst)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
}

inline void VectorAdd(const vec3_t a, const vec3_t b, vec3_t out)
{
    out[0] = a[0] + b[0];
    out[1] = a[1] + b[1];
    out[2] = a[2] + b[2];
}

constexpr int MAX_MODELS = 64;
constexpr int MAX_BONES  = 200;
constexpr int MAX_MARKS  = 2000;

constexpr BYTE CTLCODE_08OPERATOR = 0x08;
constexpr BYTE CTLCODE_20OPERATOR = 0x20;
constexpr BYTE G_MASTER           = 128;

enum
{
    PARTS_NONE                   = 0,
    PARTS_LION                   = 4,
    PARTS_WEBZEN                 = 5,
    PARTS_ATTACK_TEAM_MARK       = 6,
    PARTS_ATTACK_TEAM_MARK2      = 7,
    PARTS_ATTACK_TEAM_MARK3      = 8,
    PARTS_ATTACK_KING_TEAM_MARK  = 9,
    PARTS_ATTACK_KING_TEAM_MARK2 = 10,
    PARTS_ATTACK_KING_TEAM_MARK3 = 11,
    PARTS_DEFENSE_TEAM_MARK      = 12,
    PARTS_DEFENSE_KING_TEAM_MARK = 13,
    PARTS_END
};

enum
{
    MODEL_PLAYER             = 1,
    MODEL_XMAS_EVENT_EARRING = 10,
    MODEL_WEBZEN_MARK        = 11,
};

// Intentionally >= MAX_MODELS to match production where sprite bitmap IDs are not BMD indices.
constexpr int BITMAP_FORMATION_MARK = MAX_MODELS + 500;

enum eBuffState
{
    eBuff_Cloaking = 1,
    eBuff_GMEffect = 2,
};

struct OBJECT
{
    int            Type                = 0;
    bool           Live                = false;
    bool           Visible             = false;
    bool           LightEnable         = false;
    bool           ContrastEnable      = false;
    bool           AlphaEnable         = false;
    bool           EnableBoneMatrix    = false;
    OBJECT*        Owner               = nullptr;
    BYTE           SubType             = 0;
    int            HiddenMesh          = -1;
    int            BlendMesh           = -1;
    float          BlendMeshLight      = 1.f;
    float          Scale               = 1.f;
    int            LifeTime            = 0;
    float          Alpha               = 1.f;
    float          AlphaTarget         = 1.f;
    bool           EnableShadow        = false;
    unsigned short CurrentAction       = 0;
    unsigned short PriorAction         = 0;
    float          PriorAnimationFrame = 0.f;
    float          AnimationFrame      = 0.f;
    float          Velocity            = 0.f;
    bool           bBillBoard          = false;
    vec3_t         Light               = {0.f, 0.f, 0.f};
    vec3_t         HeadAngle           = {0.f, 0.f, 0.f};
    vec3_t         Position            = {0.f, 0.f, 0.f};
    vec3_t         Angle               = {0.f, 0.f, 0.f};
    vec34_t*       BoneTransform       = nullptr;
    bool           HasGmBuff           = false;
    bool           HasCloakingBuff     = false;
};

struct CHARACTER
{
    OBJECT Object{};
    BYTE   CtlCode        = 0;
    BYTE   EtcPart        = 0;
    BYTE   GuildStatus    = 0;
    short  GuildMarkIndex = -1;
    void*  m_pParts       = nullptr;
    void*  m_pTempParts   = nullptr;
};

struct BMD
{
    unsigned short CurrentAction = 0;
    vec3_t         BodyLight     = {0.f, 0.f, 0.f};

    void TransformPosition(float (*Matrix)[4], vec3_t Position, vec3_t WorldPosition, bool Translate = false);
    bool PlayAnimation(float* AnimationFrame, float* PriorAnimationFrame, unsigned short* PriorAction, float Speed,
                       vec3_t Origin, vec3_t Angle);
};

struct MARK_t
{
    wchar_t UnionName[16] = {};
    wchar_t GuildName[16] = {};
};

extern BMD*   Models;
extern MARK_t GuildMark[MAX_MARKS];

BOOL g_isCharacterBuff(OBJECT* o, int buff);
void g_CharacterClearBuff(OBJECT* o);
void RenderObject(OBJECT* o, bool Translate = false, int Select = 0, int ExtraMon = 0);
int  CreateSprite(int Type, vec3_t Position, float Scale, vec3_t Light, OBJECT* Owner, float Rotation = 0.f,
                  int SubType = 0);

namespace battleCastle
{
bool IsBattleCastleStart();
}

struct CSPartsStubState
{
    bool   battleCastleStarted   = true;
    int    transformCalls        = 0;
    int    playAnimationCalls    = 0;
    int    renderObjectCalls     = 0;
    int    createSpriteCalls     = 0;
    int    lastSpriteType        = -1;
    int    lastSpriteSubType     = -1;
    int    lastRenderObjectType  = -1;
    int    lastTransformModelIdx = -1;
    int    lastAnimModelIdx      = -1;
    vec3_t lastSpritePosition    = {0.f, 0.f, 0.f};
};

CSPartsStubState& GetCSPartsStubState();
void              ResetCSPartsStubEnvironment();
