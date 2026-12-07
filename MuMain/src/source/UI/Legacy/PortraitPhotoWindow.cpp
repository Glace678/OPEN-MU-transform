// Purpose: Portrait Photo Window behavior and layout.
// Entry points: the public UI class methods defined below.
// Collaborators: legacy widgets, the input router and rendering services.
// Invariant: draw and input share active window state.
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "Core/Platform/GameTextDC.h"
#include "UIWindows.h"
#include "Core/Time/FrameTimerScheduler.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInterface.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/AI/GOBoid.h"
#include "UIManager.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Core/GlobalUBO.h"
#include "Character/CSParts.h"
#include "GameLogic/Skills/SummonSystem.h"
#include "World/MapInfra/MapManager.h"
#include "Character/CharacterManager.h"
#include "Audio/DSPlaySound.h"
#include "UI/NewUI/NewUISystem.h"
#include "Camera/CameraProjection.h"
#include "Core/Utilities/Log/ErrorReport.h"
#include "I18N/All.h"

extern int              g_iChatInputType;
extern DWORD            g_dwActiveUIID;
extern DWORD            g_dwMouseUseUIID;
extern CUITextInputBox* g_pSingleTextInputBox;
extern DWORD            g_dwTopWindow;
extern DWORD            g_dwKeyFocusUIID;
extern void             ReceiveLetterText(std::span<const BYTE> ReceiveBuffer, bool isCached);


extern int g_iLetterReadNextPos_x, g_iLetterReadNextPos_y;
void SetLineColor(int iType, float fAlphaRate = 1.0f);
void RenderWindowVLine(float x,float y,float h);
void RenderWindowHLine(float x,float y,float w);
bool TestAlphabeticOrder(const wchar_t* left, const wchar_t* right, BOOL* equal = nullptr);

extern int  gix, giy;
extern void MoveCharacter(CHARACTER* c, OBJECT* o);
extern void MoveCharacterVisual(CHARACTER* c, OBJECT* o);

// DXP-07d increment 6's shadow-compare diagnostic validated RenderPhotoCharacter()'s full camera
// transform (proj + the glRotatef/glRotatef/glTranslatef/glTranslatef sequence that builds this
// panel's hand-rolled "photo camera") against a CPU closed form across multiple soaks  -  the matrix
// formulas (MakeRotationX/Z, MakeTranslation, Mat4Multiply) are copied verbatim from DXP-07b's
// already-validated versions, not re-derived, since a sign/order error here reproduces exactly the
// "mirrored/upside-down character" failure mode this panel is flagged for. DXP-08a deleted the
// diagnostic and the real glMatrixMode/glPushMatrix/glLoadIdentity/glRotatef/glTranslatef/glPopMatrix
// calls it was validating (see RenderPhotoCharacter()'s own comments below)  -  this is the one panel
// of the "6 UI item-preview panels" population with a real (non-identity) camera, and the one
// without a BeginBitmap()-delegated or EndBitmap()-preceded restore, hence its own pre-panel
// snapshot below instead of a fresh GL read.
static float s_PrePhotoProj[16];
static float s_PrePhotoView[16];

// Column-major float[16], matching glGetFloatv layout. out = a * b (GL right-multiply composition,
// applying b first, then a)  -  same formulas as ZzzOpenglUtil.cpp's DXP-07b helpers, copied verbatim.
static void PhotoMat4Multiply(float* out, const float* a, const float* b)
{
    float result[16];
    for (int col = 0; col < 4; ++col)
    {
        for (int row = 0; row < 4; ++row)
        {
            double sum = 0.0;
            for (int k = 0; k < 4; ++k)
                sum += (double)a[k * 4 + row] * (double)b[col * 4 + k];
            result[col * 4 + row] = (float)sum;
        }
    }
    memcpy(out, result, sizeof(result));
}

static void PhotoMakeRotationX(float degrees, float* out)
{
    float rad = degrees * Q_PI / 180.0f;
    float c = cosf(rad), s = sinf(rad);
    float m[16] = {1.f, 0.f, 0.f, 0.f, 0.f, c, s, 0.f, 0.f, -s, c, 0.f, 0.f, 0.f, 0.f, 1.f};
    memcpy(out, m, sizeof(m));
}

static void PhotoMakeRotationZ(float degrees, float* out)
{
    float rad = degrees * Q_PI / 180.0f;
    float c = cosf(rad), s = sinf(rad);
    float m[16] = {c, s, 0.f, 0.f, -s, c, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f};
    memcpy(out, m, sizeof(m));
}

static void PhotoMakeTranslation(float x, float y, float z, float* out)
{
    float m[16] = {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, x, y, z, 1.f};
    memcpy(out, m, sizeof(m));
}

void CUIPhotoViewer::SetPortraitCamera()
{
    auto* c = &m_PhotoChar;
    auto* o = &c->Object;
    // Snapshot the CPU source of truth before this panel overwrites GlobalUBO  -  this panel has no
    // EndBitmap()/BeginBitmap() bracket of its own (unlike every other DXP-07d panel), so its
    // restore below needs this snapshot instead of either of those idioms.
    memcpy(s_PrePhotoProj, GlobalUBO::Instance().GetProj(), sizeof(s_PrePhotoProj));
    memcpy(s_PrePhotoView, GlobalUBO::Instance().GetView(), sizeof(s_PrePhotoView));

    SaveCameraPerspective();
    glViewport2(m_iPos_x * g_fScreenRate_x, m_iPos_y * g_fScreenRate_y, m_iWidth * g_fScreenRate_x,
                141 * g_fScreenRate_y);
    gluPerspective2(1.f, (float)(m_iWidth * g_fScreenRate_x) / (float)(141 * g_fScreenRate_y), 2000,
                    20000);  //g_Camera.ViewNear,g_Camera.ViewFar);

    // DXP-08a: the matching glMatrixMode/glPushMatrix/glLoadIdentity(x2) bracket and
    // CameraProjection::GetOpenGLMatrix(g_Camera.Matrix) read are deleted  -  g_Camera.Matrix is
    // identity here (matching the original glLoadIdentity()-before-rotate capture; the real photo
    // camera below feeds GlobalUBO directly, not g_Camera.Matrix, same as every other panel).
    static const float s_IdentityCameraMatrix[3][4] = {
        {1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}};
    memcpy(g_Camera.Matrix, s_IdentityCameraMatrix, sizeof(g_Camera.Matrix));

    EnableDepthTest();
    EnableDepthMask();

    // DXP-08a: the real glRotatef/glRotatef/glTranslatef/glTranslatef sequence that used to build
    // this panel's "photo camera" is deleted  -  DXP-07d increment 6 already proved the CPU closed
    // form below matches bit-for-bit across multiple soaks, and GlobalUBO (fed from that closed
    // form just below) is the only consumer (same finding used for every other
    // panel and for BeginOpengl/BeginBitmap in Category 3).
    // CPU closed form for the same camera  -  proj = gluPerspective(1.f deg, aspect, 2000, 20000)
    // closed form (this panel's own literal near/far, unlike RENDER_ITEMVIEW_NEAR/FAR
    // elsewhere); view = Rx(-90) * Rz(-90) * T(-10000,0,-75) * T(-o->Position...) composed in
    // GL's right-multiply order (translate applied first, closest to the vertex  -  matches the
    // glRotatef/glRotatef/glTranslatef/glTranslatef call order above exactly).
    {
        float aspect = (m_iWidth * g_fScreenRate_x) / (141.f * g_fScreenRate_y);
        float fovRad = 1.f * 0.5f * Q_PI / 180.0f;
        float f      = 1.0f / tanf(fovRad);
        float zNear = 2000.f, zFar = 20000.f;
        float cpuProj[16];
        BuildPerspectiveProjection(f, aspect, zNear, zFar, cpuProj);

        float rx[16];
        PhotoMakeRotationX(-90.0f, rx);
        float rz[16];
        PhotoMakeRotationZ(-90.0f, rz);
        float t1[16];
        PhotoMakeTranslation(-10000.0f, 0.0f, -75.f, t1);
        float t2[16];
        if (c->Helper.Type == MODEL_DARK_HORSE_ITEM)
            PhotoMakeTranslation(-o->Position[0], -o->Position[1], -o->Position[2] - 50.0f, t2);
        else
            PhotoMakeTranslation(-o->Position[0], -o->Position[1], -o->Position[2], t2);

        float m1[16];
        PhotoMat4Multiply(m1, rx, rz);
        float m2[16];
        PhotoMat4Multiply(m2, m1, t1);
        float cpuView[16];
        PhotoMat4Multiply(cpuView, m2, t2);

        GlobalUBO::Instance().SetProj(cpuProj);
        GlobalUBO::Instance().SetView(cpuView);
    }
}
void CUIPhotoViewer::RenderPhotoCharacter()
{
    float fPos_x = m_iPos_x * 1.2f + m_iWidth / 2 - 50;
    float fPos_y = m_iPos_y * 1.2f + m_iHeight * 1.2f - 62;

    CHARACTER* c            = &m_PhotoChar;
    OBJECT*    o            = &c->Object;
    int        WorldBackup  = gMapManager.WorldActive;
    gMapManager.WorldActive = WD_0LORENCIA;
    MoveCharacter(c, o);
    MoveCharacterVisual(c, o);
    MoveMount(&m_PhotoHelper, TRUE);
    gMapManager.WorldActive = WorldBackup;

    SetPortraitCamera();

    Vector(0.0f, 0.0f, m_fCurrentAngle, o->Angle);

    DisableAlphaTestRaw();
    EnableTexture2D();
    EnableDepthTest();
    EnableCullFace();
    EnableDepthMask();
    bool AlphaTestEnable = false;

    TextureEnable   = true;
    DepthTestEnable = true;
    CullFaceEnable  = true;
    DepthMaskEnable = true;
    SetDepthFuncLEqual();
    SetAlphaFuncRef(0.25f);
    DisableFog();
    ClearDepthBuffer();
    o->Scale            = 0.7f * m_fCurrentZoom;
    m_PhotoHelper.Scale = m_fPhotoHelperScale * m_fCurrentZoom;
    Vector(1, 1, 1, o->Light);
    Vector(1, 1, 1, m_PhotoHelper.Light);

    c->HideShadow = true;
    if (c->Wing.Type != -1 && m_iSettingAnimation > AT_HEALING1)
        c->SafeZone = true;
    else
        c->SafeZone = false;
    if (c->Helper.Type == MODEL_HORN_OF_UNIRIA)
        m_PhotoHelper.Position[2] += 10;
    else if (c->Helper.Type == MODEL_HORN_OF_DINORANT)
        m_PhotoHelper.Position[2] += 25;
    RenderMount(&m_PhotoHelper, TRUE);
    if (c->Helper.Type == MODEL_HORN_OF_UNIRIA)
        m_PhotoHelper.Position[2] -= 10;
    else if (c->Helper.Type == MODEL_HORN_OF_DINORANT)
        m_PhotoHelper.Position[2] -= 25;
    RenderCharacter(c, o);

    // DXP-08a: the matching glMatrixMode/glPopMatrix pops are deleted  -  GlobalUBO is restored
    // directly from the pre-panel snapshot taken at entry instead of a fresh GL read.
    glViewport2(0, 0, WindowWidth, WindowHeight);
    RestoreCameraPerspective();
    GlobalUBO::Instance().SetProj(s_PrePhotoProj);
    GlobalUBO::Instance().SetView(s_PrePhotoView);
}

void CUIPhotoViewer::SetGesture(int id)
{
    struct Pose { int id, male, female; };
    static constexpr Pose gestures[] = {
        {AT_SIT1, PLAYER_SIT1, PLAYER_SIT_FEMALE1},
        {AT_POSE1, PLAYER_POSE1, PLAYER_POSE_FEMALE1},
        {AT_HEALING1, PLAYER_HEALING1, PLAYER_HEALING_FEMALE1},
        {AT_GREETING1, PLAYER_GREETING1, PLAYER_GREETING_FEMALE1},
        {AT_GOODBYE1, PLAYER_GOODBYE1, PLAYER_GOODBYE_FEMALE1},
        {AT_CLAP1, PLAYER_CLAP1, PLAYER_CLAP_FEMALE1},
        {AT_GESTURE1, PLAYER_GESTURE1, PLAYER_GESTURE_FEMALE1},
        {AT_DIRECTION1, PLAYER_DIRECTION1, PLAYER_DIRECTION_FEMALE1},
        {AT_UNKNOWN1, PLAYER_UNKNOWN1, PLAYER_UNKNOWN_FEMALE1},
        {AT_CRY1, PLAYER_CRY1, PLAYER_CRY_FEMALE1},
        {AT_AWKWARD1, PLAYER_AWKWARD1, PLAYER_AWKWARD_FEMALE1},
        {AT_SEE1, PLAYER_SEE1, PLAYER_SEE_FEMALE1},
        {AT_CHEER1, PLAYER_CHEER1, PLAYER_CHEER_FEMALE1},
        {AT_WIN1, PLAYER_WIN1, PLAYER_WIN_FEMALE1},
        {AT_SMILE1, PLAYER_SMILE1, PLAYER_SMILE_FEMALE1},
        {AT_SLEEP1, PLAYER_SLEEP1, PLAYER_SLEEP_FEMALE1},
        {AT_COLD1, PLAYER_COLD1, PLAYER_COLD_FEMALE1},
        {AT_AGAIN1, PLAYER_AGAIN1, PLAYER_AGAIN_FEMALE1},
    };
    for (const auto& pose : gestures)
    {
        if (pose.id != id)
            continue;
        SetAction(&m_PhotoChar.Object, gCharacterManager.IsFemale(m_PhotoChar.Class) ? pose.female : pose.male);
        return;
    }
}

int CUIPhotoViewer::NextPortraitAnimation(int iCurrentAni, int iMoveDir)
{
    if (m_PhotoHelper.Live == true &&
        (m_PhotoHelper.Type == MODEL_UNICON || m_PhotoHelper.Type == MODEL_PEGASUS ||
         m_PhotoHelper.Type == MODEL_DARK_HORSE ||
         (m_PhotoHelper.Type >= MODEL_FENRIR_BLACK && m_PhotoHelper.Type <= MODEL_FENRIR_GOLD)))
    {
        static const int MAX_POSE_NUM         = 3;
        static int       siPose[MAX_POSE_NUM] = {AT_STAND1, AT_MOVE1, AT_ATTACK1};

        int iCurrentAniArray = 0;

        for (int i = 0; i < MAX_POSE_NUM; ++i)
        {
            iCurrentAniArray = i;
            if (iCurrentAni == siPose[i])
                break;
        }

        iCurrentAniArray += iMoveDir;
        if (iCurrentAniArray < 0)
            iCurrentAniArray = MAX_POSE_NUM * 100 + iCurrentAniArray;
        iCurrentAniArray %= MAX_POSE_NUM;
        iCurrentAni = siPose[iCurrentAniArray];
    }
    else
    {
        static const int MAX_POSE_NUM   = 24;
        static int siPose[MAX_POSE_NUM] = {AT_STAND1, AT_GREETING1, AT_CLAP1,  AT_GESTURE1, AT_DIRECTION1, AT_AWKWARD1,
                                           AT_CRY1,   AT_SEE1,      AT_CHEER1, AT_UNKNOWN1, AT_WIN1,       AT_SMILE1,
                                           AT_SLEEP1, AT_COLD1,     AT_AGAIN1, AT_RESPECT1, AT_SALUTE1,    AT_GOODBYE1,
                                           AT_MOVE1,  AT_RUSH1,     AT_SIT1,   AT_POSE1,    AT_HEALING1,   AT_ATTACK1};

        int iCurrentAniArray = 0;
        for (int i = 0; i < MAX_POSE_NUM; ++i)
        {
            iCurrentAniArray = i;
            if (iCurrentAni == siPose[i])
                break;
        }

        iCurrentAniArray += iMoveDir;
        if (iCurrentAniArray < 0)
            iCurrentAniArray = MAX_POSE_NUM * 100 + iCurrentAniArray;
        iCurrentAniArray %= MAX_POSE_NUM;
        iCurrentAni = siPose[iCurrentAniArray];
    }
    return iCurrentAni;
}
int CUIPhotoViewer::SetPhotoPose(int iCurrentAni, int iMoveDir)
{
    iCurrentAni = NextPortraitAnimation(iCurrentAni, iMoveDir);

    CHARACTER* c           = &m_PhotoChar;
    OBJECT*    o           = &c->Object;
    int        WorldBackup = gMapManager.WorldActive;
    switch (iCurrentAni)
    {
        case AT_STAND1:
            gMapManager.WorldActive = WD_0LORENCIA;
            SetPlayerStop(c);
            gMapManager.WorldActive = WorldBackup;
            break;
        case AT_ATTACK1:
            gMapManager.WorldActive = WD_0LORENCIA;
            SetPlayerAttack(c);
            gMapManager.WorldActive  = WorldBackup;
            c->AttackTime            = 1;
            c->Object.AnimationFrame = 0;
            c->TargetCharacter       = -1;
            break;
        case AT_MOVE1:
            gMapManager.WorldActive = WD_0LORENCIA;
            SetPlayerWalk(c);
            gMapManager.WorldActive = WorldBackup;
            break;
        case AT_RESPECT1:
            SetAction(o, PLAYER_RESPECT1);
            break;
        case AT_SALUTE1:
            SetAction(o, PLAYER_SALUTE1);
            break;
        case AT_RUSH1:
            SetAction(o, PLAYER_RUSH1);
            break;
        default:
            SetGesture(iCurrentAni);
            break;
    }
    MoveCharacter(c, o);
    MoveCharacterVisual(c, o);
    m_iCurrentAnimation = iCurrentAni;
    return iCurrentAni;
}

CUIPhotoViewer::CUIPhotoViewer()
{
    m_bIsInitialized     = FALSE;
    m_iSettingAnimation  = 0;
    m_iCurrentFrame      = 0;
    m_bActionRepeatCheck = FALSE;
    m_fSettingAngle      = 0;
    m_fCurrentAngle      = 0;
    m_fRotateClickPos_x  = 0;
    m_fSettingZoom       = 1.0f;
    m_fCurrentZoom       = 1.0f;
    m_bHelpEnable        = FALSE;
    m_bUpdatePlayer      = FALSE;
    m_fPhotoHelperScale  = 0;
    m_iCurrentAnimation  = 0;
    m_bIsWebzenMail      = FALSE;
}

CUIPhotoViewer::~CUIPhotoViewer()
{
    g_SummonSystem.RemoveEquipEffects(&m_PhotoChar);
    DeleteCloth(&m_PhotoChar, &m_PhotoChar.Object);
}

void CUIPhotoViewer::Init(int iInitType)
{
    if (iInitType < 0)
        return;

    m_PhotoHelper.Initialize();

    m_PhotoChar.Initialize();

    CreateCharacterPointer(&m_PhotoChar, MODEL_PLAYER, (Hero->PositionX), (Hero->PositionY), 0);

    // Move
    Vector(-300, -300, -300, m_PhotoChar.Object.Position);

    m_bIsInitialized = TRUE;
}

BOOL CompareItemEqual(const PART_t* item1, const PART_t* item2)
{
    return (item1->Type == item2->Type && item1->Level == item2->Level &&
            item1->ExcellentFlags == item2->ExcellentFlags);
}

BOOL CompareItemEqual(const PART_t* item1, const ITEM* item2, int iDefaultValue)
{
    if (item2->Type == -1)
    {
        return (item1->Type == iDefaultValue && item1->Level == item2->Level &&
                item1->ExcellentFlags == item2->ExcellentFlags);
    }
    else
    {
        return (item1->Type == item2->Type + MODEL_ITEM && item1->Level == item2->Level &&
                item1->ExcellentFlags == item2->ExcellentFlags);
    }
}

void SetItemToPhoto(PART_t* itemDest, const ITEM* itemSrc, int iDefaultValue)
{
    if (itemSrc->Type == -1)
    {
        itemDest->Type           = iDefaultValue;
        itemDest->Level          = itemSrc->Level;
        itemDest->ExcellentFlags = itemSrc->ExcellentFlags;
    }
    else
    {
        itemDest->Type           = itemSrc->Type + MODEL_ITEM;
        itemDest->Level          = itemSrc->Level;
        itemDest->ExcellentFlags = itemSrc->ExcellentFlags;
    }
}

void CUIPhotoViewer::CopyEquippedModel(BOOL bChangeArmor, BOOL bChangeWeapon, BOOL bChangeWing, BOOL bChangeHelper)
{
    int i = 0;
    if (bChangeArmor == TRUE)
    {
        DeleteCloth(&m_PhotoChar, NULL, NULL);
        memcpy(&m_PhotoChar.BodyPart, &Hero->BodyPart, sizeof(PART_t) * MAX_BODYPART);
        for (i = 0; i < MAX_BODYPART; ++i)
        {
            m_PhotoChar.BodyPart[i].m_pCloth[0]  = NULL;
            m_PhotoChar.BodyPart[i].m_pCloth[1]  = NULL;
            m_PhotoChar.BodyPart[i].m_byNumCloth = 0;
        }
    }
    if (bChangeWeapon == TRUE)
    {
        memcpy(&m_PhotoChar.Weapon, &Hero->Weapon, sizeof(PART_t) * 2);
    }
    if (bChangeWing == TRUE)
    {
        memcpy(&m_PhotoChar.Wing, &Hero->Wing, sizeof(PART_t));
        DeleteCloth(NULL, &m_PhotoChar.Object, NULL);
    }
    if (bChangeHelper == TRUE)
    {
        memcpy(&m_PhotoChar.Helper, &Hero->Helper, sizeof(PART_t));
    }
}

void CUIPhotoViewer::CopyTransformedModel(BOOL bChangeArmor, BOOL bChangeWeapon, BOOL bChangeWing, BOOL bChangeHelper)
{
    int i = 0;
    if (bChangeArmor == TRUE)
    {
        DeleteCloth(&m_PhotoChar, NULL, NULL);

        m_PhotoChar.BodyPart[BODYPART_HEAD].Type = static_cast<int>(MODEL_BODY_HELM) + Hero->SkinIndex;
        SetItemToPhoto(&m_PhotoChar.BodyPart[BODYPART_HELM], &CharacterMachine->Equipment[EQUIPMENT_HELM],
                       static_cast<int>(MODEL_BODY_HELM) + Hero->SkinIndex);
        SetItemToPhoto(&m_PhotoChar.BodyPart[BODYPART_ARMOR], &CharacterMachine->Equipment[EQUIPMENT_ARMOR],
                       static_cast<int>(MODEL_BODY_ARMOR) + Hero->SkinIndex);
        SetItemToPhoto(&m_PhotoChar.BodyPart[BODYPART_PANTS], &CharacterMachine->Equipment[EQUIPMENT_PANTS],
                       static_cast<int>(MODEL_BODY_PANTS) + Hero->SkinIndex);
        SetItemToPhoto(&m_PhotoChar.BodyPart[BODYPART_GLOVES], &CharacterMachine->Equipment[EQUIPMENT_GLOVES],
                       static_cast<int>(MODEL_BODY_GLOVES) + Hero->SkinIndex);
        SetItemToPhoto(&m_PhotoChar.BodyPart[BODYPART_BOOTS], &CharacterMachine->Equipment[EQUIPMENT_BOOTS],
                       static_cast<int>(MODEL_BODY_BOOTS) + Hero->SkinIndex);

        for (i = 0; i < MAX_BODYPART; ++i)
        {
            m_PhotoChar.BodyPart[i].m_pCloth[0]  = NULL;
            m_PhotoChar.BodyPart[i].m_pCloth[1]  = NULL;
            m_PhotoChar.BodyPart[i].m_byNumCloth = 0;
        }
    }
    if (bChangeWeapon == TRUE)
    {
        for (i = 0; i < 2; ++i)
        {
            SetItemToPhoto(&m_PhotoChar.Weapon[i], &CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT + i], -1);
        }
    }
    if (bChangeWing == TRUE)
    {
        SetItemToPhoto(&m_PhotoChar.Wing, &CharacterMachine->Equipment[EQUIPMENT_WING], -1);
    }
    if (bChangeHelper == TRUE)
    {
        SetItemToPhoto(&m_PhotoChar.Helper, &CharacterMachine->Equipment[EQUIPMENT_HELPER], -1);
    }
}

void CUIPhotoViewer::RefreshPortraitMount(BOOL bChangeHelper, BOOL bChangeWeapon)
{
    if (bChangeHelper == TRUE)
    {
        SetPhotoPose(AT_STAND1);
        m_iSettingAnimation = AT_STAND1;
    }
    else
    {
        SetPhotoPose(m_iCurrentAnimation);
    }

    if (bChangeHelper == TRUE || bChangeWeapon == TRUE)
    {
        m_PhotoHelper.Live = false;
        switch (m_PhotoChar.Helper.Type - MODEL_HELPER)
        {
            case 0:
                CreateMountSub(MODEL_HELPER, m_PhotoChar.Object.Position, &m_PhotoChar.Object, &m_PhotoHelper);
                break;
            case 2:
                CreateMountSub(MODEL_UNICON, m_PhotoChar.Object.Position, &m_PhotoChar.Object, &m_PhotoHelper);
                break;
            case 3:
                CreateMountSub(MODEL_PEGASUS, m_PhotoChar.Object.Position, &m_PhotoChar.Object, &m_PhotoHelper);
                break;
            case 4:
                CreateMountSub(MODEL_DARK_HORSE, m_PhotoChar.Object.Position, &m_PhotoChar.Object, &m_PhotoHelper);
                break;
            case 37:  // Fenrir mail equipment.
                if (m_PhotoChar.Helper.ExcellentFlags == 0x01)
                {
                    CreateMountSub(MODEL_FENRIR_BLACK, m_PhotoChar.Object.Position, &m_PhotoChar.Object,
                                   &m_PhotoHelper);
                }
                else if (m_PhotoChar.Helper.ExcellentFlags == 0x02)
                {
                    CreateMountSub(MODEL_FENRIR_BLUE, m_PhotoChar.Object.Position, &m_PhotoChar.Object, &m_PhotoHelper);
                }
                else if (m_PhotoChar.Helper.ExcellentFlags == 0x04)
                {
                    CreateMountSub(MODEL_FENRIR_GOLD, m_PhotoChar.Object.Position, &m_PhotoChar.Object, &m_PhotoHelper);
                }
                else
                {
                    CreateMountSub(MODEL_FENRIR_RED, m_PhotoChar.Object.Position, &m_PhotoChar.Object, &m_PhotoHelper);
                }
                break;
        }
        m_PhotoHelper.Alpha = 0;
        m_fPhotoHelperScale = m_PhotoHelper.Scale * 0.7f / m_PhotoChar.Object.Scale;
    }
}

void CUIPhotoViewer::FindChangedEquipment(BOOL& bChangeArmor, BOOL& bChangeWeapon, BOOL& bChangeWing,
                                         BOOL& bChangeHelper)
{
    int i = 0;
    if (Hero->Change == FALSE)
    {
        for (i = 0; i < MAX_BODYPART; ++i)
        {
            if (CompareItemEqual(&m_PhotoChar.BodyPart[i], &Hero->BodyPart[i]) == FALSE)
            {
                bChangeArmor = TRUE;
                break;
            }
        }
        for (i = 0; i < 2; ++i)
        {
            if (CompareItemEqual(&m_PhotoChar.Weapon[i], &Hero->Weapon[i]) == FALSE)
            {
                bChangeWeapon = TRUE;
                break;
            }
        }
        if (CompareItemEqual(&m_PhotoChar.Wing, &Hero->Wing) == FALSE)
            bChangeWing = TRUE;
        if (CompareItemEqual(&m_PhotoChar.Helper, &Hero->Helper) == FALSE)
            bChangeHelper = TRUE;
    }
    else  // Transformed appearance.
    {
        if (CompareItemEqual(&m_PhotoChar.BodyPart[BODYPART_HELM], &CharacterMachine->Equipment[EQUIPMENT_HELM],
                             static_cast<int>(MODEL_BODY_HELM) + Hero->SkinIndex) == FALSE)
            bChangeArmor = TRUE;
        else if (CompareItemEqual(&m_PhotoChar.BodyPart[BODYPART_ARMOR], &CharacterMachine->Equipment[EQUIPMENT_ARMOR],
                                  static_cast<int>(MODEL_BODY_ARMOR) + Hero->SkinIndex) == FALSE)
            bChangeArmor = TRUE;
        else if (CompareItemEqual(&m_PhotoChar.BodyPart[BODYPART_PANTS], &CharacterMachine->Equipment[EQUIPMENT_PANTS],
                                  static_cast<int>(MODEL_BODY_PANTS) + Hero->SkinIndex) == FALSE)
            bChangeArmor = TRUE;
        else if (CompareItemEqual(&m_PhotoChar.BodyPart[BODYPART_GLOVES],
                                  &CharacterMachine->Equipment[EQUIPMENT_GLOVES],
                                  static_cast<int>(MODEL_BODY_GLOVES) + Hero->SkinIndex) == FALSE)
            bChangeArmor = TRUE;
        else if (CompareItemEqual(&m_PhotoChar.BodyPart[BODYPART_BOOTS], &CharacterMachine->Equipment[EQUIPMENT_BOOTS],
                                  static_cast<int>(MODEL_BODY_BOOTS) + Hero->SkinIndex) == FALSE)
            bChangeArmor = TRUE;

        for (i = 0; i < 2; ++i)
        {
            if (CompareItemEqual(&m_PhotoChar.Weapon[i], &CharacterMachine->Equipment[EQUIPMENT_WEAPON_RIGHT + i],
                                 -1) == FALSE)
            {
                bChangeWeapon = TRUE;
                break;
            }
        }
        if (CompareItemEqual(&m_PhotoChar.Wing, &CharacterMachine->Equipment[EQUIPMENT_WING], -1) == FALSE)
            bChangeWing = TRUE;
        if (CompareItemEqual(&m_PhotoChar.Helper, &CharacterMachine->Equipment[EQUIPMENT_HELPER], -1) == FALSE)
            bChangeHelper = TRUE;
    }
}
void CUIPhotoViewer::CopyPlayer()
{
    if (m_bIsInitialized == FALSE)
        return;

    if (m_PhotoChar.Class != Hero->Class)
    {
        m_PhotoChar.Class = Hero->Class;
        SetChangeClass(&m_PhotoChar);
    }

    int i;
    int maxClass = MAX_CLASS;

    BOOL bChangeArmor  = FALSE;
    BOOL bChangeWeapon = FALSE;
    BOOL bChangeWing   = FALSE;
    BOOL bChangeHelper = FALSE;
    FindChangedEquipment(bChangeArmor, bChangeWeapon, bChangeWing, bChangeHelper);

    if (bChangeArmor == FALSE && bChangeWeapon == FALSE && bChangeWing == FALSE && bChangeHelper == FALSE)
        return;

    if (Hero->Change == FALSE)
    {
        CopyEquippedModel(bChangeArmor, bChangeWeapon, bChangeWing, bChangeHelper);
    }
    else  // Transformed appearance.
    {
        CopyTransformedModel(bChangeArmor, bChangeWeapon, bChangeWing, bChangeHelper);
    }

    RefreshPortraitMount(bChangeHelper, bChangeWeapon);
}

void CUIPhotoViewer::SetClass(CLASS_TYPE byClass)
{
    if (m_bIsInitialized == FALSE)
        return;
    CHARACTER* c            = CharactersClient;
    CharactersClient        = &m_PhotoChar;
    CharactersClient->Class = byClass;
    SetChangeClass(CharactersClient);
    CharactersClient = c;
}

void CUIPhotoViewer::SetEquipmentPacket(BYTE* pbyEquip)
{
    if (m_bIsInitialized == FALSE)
        return;
    //CHARACTER *c = CharactersClient;
    //CharactersClient = &m_PhotoChar;

    ReadEquipmentExtended(0, 0, pbyEquip, &m_PhotoChar, &m_PhotoHelper);

    m_fPhotoHelperScale = m_PhotoHelper.Scale * 0.7f / Hero->Object.Scale;

    if (m_PhotoChar.Wing.Type != -1 && m_iSettingAnimation > AT_HEALING1)
        m_PhotoChar.SafeZone = true;
    else
        m_PhotoChar.SafeZone = false;
}

void CUIPhotoViewer::SetAngle(float fDegree)
{
    if (m_bIsInitialized == FALSE)
        return;
    OBJECT* o = &m_PhotoChar.Object;
    Vector(-20.f, 5.f, 60.f, o->Angle);

    m_fSettingAngle = fDegree;
    m_fCurrentAngle = fDegree;
}

void CUIPhotoViewer::SetZoom(float fZoom)
{
    m_fSettingZoom = fZoom;
    m_fCurrentZoom = fZoom;
}

void CUIPhotoViewer::SetAnimation(int iAnimationType)
{
    m_iSettingAnimation = iAnimationType;
    SetPhotoPose(m_iSettingAnimation);
}

void CUIPhotoViewer::ChangeAnimation(int iMoveDir)
{
    m_iSettingAnimation  = SetPhotoPose(m_iSettingAnimation, iMoveDir);
    m_iCurrentFrame      = 0;
    m_bActionRepeatCheck = TRUE;
}

void CUIPhotoViewer::SetID(const wchar_t* pszID)
{
    if (pszID == NULL)
        return;
    wcsncpy_s(m_PhotoChar.ID, _countof(m_PhotoChar.ID), pszID, _TRUNCATE);
}

extern bool EquipmentSuccess;

void CUIPhotoViewer::HandlePortraitDrag()
{
    if (GetState() == UISTATE_NORMAL && CheckMouseIn(m_iPos_x + 1, m_iPos_y + m_iHeight - 17, 16, 16) == TRUE)
    {
        MouseOnWindow = true;
        if (MouseLButtonPush)
        {
            m_bHelpEnable    = (m_bHelpEnable + 1) % 2;
            MouseLButtonPush = FALSE;
            MouseLButton     = FALSE;
        }
    }
    else if (CheckMouseIn(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight) == TRUE)
    {
        MouseOnWindow = true;
        if (MouseLButtonPush)
        {
            m_bHelpEnable = FALSE;
            if (GetState() == UISTATE_NORMAL && g_dwActiveUIID == 0)
            {
                g_dwActiveUIID = GetUIID();
                SetState(UISTATE_SCROLL);
                m_fRotateClickPos_x = MouseX;
                SetFocus(g_hWnd);
            }
        }
        else if (MouseRButtonPush)
        {
            m_bHelpEnable   = FALSE;
            m_fCurrentAngle = m_fSettingAngle;
            m_fCurrentZoom  = m_fSettingZoom;
        }
        else if (MouseWheel != 0)
        {
            m_bHelpEnable = FALSE;
            m_fCurrentZoom += MouseWheel / 50.0f;
            if (m_fCurrentZoom > 1.1f)
                m_fCurrentZoom = 1.1f;
            else if (m_fCurrentZoom < 0.8f)
                m_fCurrentZoom = 0.8f;
            MouseWheel = 0;
        }
    }
    if (GetState() == UISTATE_SCROLL)
    {
        if (MouseLButtonPush)
        {
            MouseOnWindow = true;
            m_fCurrentAngle += (MouseX - m_fRotateClickPos_x);
            m_fRotateClickPos_x = MouseX;
        }
        else
        {
            SetState(UISTATE_NORMAL);
            if (g_dwActiveUIID == GetUIID())
                g_dwActiveUIID = 0;
        }
    }
}
BOOL CUIPhotoViewer::DoMouseAction()
{
    if (m_bIsWebzenMail == TRUE)
    {
        if (CheckMouseIn(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight) == TRUE)
        {
            MouseOnWindow = true;
        }
        return TRUE;
    }

    if (m_bUpdatePlayer == TRUE && EquipmentSuccess == true)
    {
        CopyPlayer();
    }

    m_PhotoChar.EtcPart = Hero->EtcPart;

    if (CheckOption(UIPHOTOVIEWER_CANCONTROL))
    {
        HandlePortraitDrag();
    }
    else
    {
        if (GetState() == UISTATE_NORMAL && CheckMouseIn(m_iPos_x, m_iPos_y, m_iWidth, m_iHeight) == TRUE)
        {
            MouseOnWindow = true;
            if (MouseLButtonPush)
            {
                MouseLButtonPush = FALSE;
                MouseLButton     = FALSE;
            }
        }
    }
    return TRUE;
}

extern int     TextNum;
extern wchar_t TextList[50][100];
extern int     TextListColor[50];
extern int     TextBold[50];
extern SIZE    Size[50];

void CUIPhotoViewer::Render()
{
    if (m_bIsWebzenMail == TRUE)
    {
        glColor4f(0.f, 0.f, 0.f, 1.0f);
        RenderColor(m_iPos_x, m_iPos_y, 119.f, 141.f);
        EndRenderColor();
        RenderBitmap(BITMAP_INTERFACE_EX + 22, m_iPos_x + 20, m_iPos_y + 38, 80.f, 62.f, 0.f, 0.f, 256.f / 256.f,
                     195.f / 256.f);
        return;
    }

    CHARACTER* c = &m_PhotoChar;
    OBJECT*    o = &c->Object;

    if (o->AnimationFrame < m_iCurrentFrame)
    {
        if (m_bActionRepeatCheck == FALSE && rand_fps_check(4))
        {
            m_bActionRepeatCheck = TRUE;
            SetPhotoPose(m_iSettingAnimation);
        }
        else
        {
            if (m_iSettingAnimation >= AT_STAND1 && m_iSettingAnimation <= AT_HEALING1)
                ;
            else
            {
                m_bActionRepeatCheck = FALSE;
                SetPhotoPose(AT_STAND1);
            }
        }
        m_iCurrentFrame = 0;
    }
    else
        m_iCurrentFrame = o->AnimationFrame;

    if (c->EtcPart < PARTS_LION)
    {
        DeleteParts(&m_PhotoChar);
    }
    RenderPhotoCharacter();

    if (CheckOption(UIPHOTOVIEWER_CANCONTROL))
    {
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        DisableAlphaBlend();
        if (m_bHelpEnable == FALSE)
        {
            RenderBitmap(BITMAP_INTERFACE_EX + 20, m_iPos_x + 1, m_iPos_y + m_iHeight - 17, 16.0f, 16.0f, 0.f, 0.f,
                         16.f / 16.f, 16.f / 16.f);
        }
        else
        {
            glColor4f(0.6f, 0.6f, 0.6f, 1.0f);
            RenderBitmap(BITMAP_INTERFACE_EX + 20, m_iPos_x + 2, m_iPos_y + m_iHeight - 16, 15.0f, 15.0f, 0.f, 0.f,
                         15.f / 16.f, 15.f / 16.f);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

            TextNum = 0;
            swprintf_s(TextList[TextNum], _countof(TextList[TextNum]), L"%ls", I18N::Game::WheelButtonZoomInOut);
            TextListColor[TextNum] = 0;
            TextBold[TextNum]      = false;
            TextNum++;
            swprintf_s(TextList[TextNum], _countof(TextList[TextNum]), L"%ls", I18N::Game::LeftClickRotation);
            TextListColor[TextNum] = 0;
            TextBold[TextNum]      = false;
            TextNum++;
            swprintf_s(TextList[TextNum], _countof(TextList[TextNum]), L"%ls", I18N::Game::RightClickDefault);
            TextListColor[TextNum] = 0;
            TextBold[TextNum]      = false;
            TextNum++;
            SIZE TextSize;
            MuGameTextExtent(g_pRenderText->GetFontDC(), L"Z", 1, &TextSize);
            TextSize.cy /= g_fScreenRate_y;
            RenderTipTextList(m_iPos_x + m_iWidth / 2, m_iPos_y + m_iHeight - TextNum * (TextSize.cy + 2), TextNum, 0,
                              RT3_SORT_LEFT);
        }
    }
}
