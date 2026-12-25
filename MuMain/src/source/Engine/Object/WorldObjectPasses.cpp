// Purpose: Opaque and after-character spatial passes.
// Entry points: RenderObjects and RenderObjects_AfterCharacter.
// Collaborators: camera, map visibility and model draw dispatch.
// Invariant: block and linked-list visitation follow map order.

#include "Engine/Object/WorldObjectPassClient.h"
#include "Engine/Object/WorldObjectVisibility.h"
#include "Engine/Object/WorldObjectSceneUpdate.h"

namespace
{
void SubmitWorldMesh(OBJECT* object)
{
    WorldObject::ScopedDrawFields fields(*object);
    RenderObject(object);
    DrawWorldAmbientMesh(object);
}

void SubmitAfterCharacterMesh(OBJECT* object)
{
    WorldObject::ScopedDrawFields fields(*object);
    RenderObject_AfterCharacter(object);
}

WorldObject::LoginVisibility LoginTerrainVisibility(const OBJECT* o)
{
    float fDistance_x = g_Camera.Position[0] - o->Position[0];
    float fDistance_y = g_Camera.Position[1] - o->Position[1];
    float fDistance   = sqrtf(fDistance_x * fDistance_x + fDistance_y * fDistance_y);
#ifdef _EDITOR
    float fDis = DevEditor_GetLoginObjectDist();
#else
    float fDis = LoginSceneCameraDefaults::RENDER_OBJECT_DIST;
#endif

    const bool inFrustum = TestFrustrum2D(o->Position[0] * 0.01f, o->Position[1] * 0.01f, -500.f);
    return WorldObject::LoginDrawMode(o->Type, MAX_WORLD_OBJECTS, fDistance, fDis, inFrustum);
}

bool SpecialOpaqueVisible(const OBJECT* o)
{
    const int world = gMapManager.WorldActive;
    if (g_Direction.m_CKanturu.IsMayaScene() && (o->Type == 0 || o->Type == MODEL_STORM2))
        return true;
    if (world == WD_73NEW_LOGIN_SCENE)
    {
        const auto mode = LoginTerrainVisibility(o);
        return mode == WorldObject::LoginVisibility::Landmark || mode == WorldObject::LoginVisibility::Normal;
    }
    if (world == WD_74NEW_CHARACTER_SCENE)
        return o->Type == 129 || o->Type == 98;
    const float x = o->Position[0] * 0.01f, y = o->Position[1] * 0.01f;
    if (world == WD_51HOME_6TH_CHAR)
    {
        const bool special = (o->Type >= 5 && o->Type <= 14) || o->Type == 87 || o->Type == 88
            || o->Type == 4 || o->Type == 129;
        return special && TestFrustrum2D(x, y, -400.0f);
    }
    if (IsIceCity())
        return (o->Type == 30 || o->Type == 31) && TestFrustrum2D(x, y, -600.0f);
    if (gMapManager.IsPKField() || IsDoppelGanger2())
        return (o->Type == 16 || o->Type == 67 || o->Type == 68) && TestFrustrum2D(x, y, -600.0f);
    return false;
}

void RenderObjectSpecialPass(OBJECT* o)
{
    if (SpecialOpaqueVisible(o))
        SubmitWorldMesh(o);
}

bool UsesSeparateObjectPass(const OBJECT* o)
{
    if ((gMapManager.WorldActive == WD_51HOME_6TH_CHAR) &&
        ((o->Type >= 5 && o->Type <= 14) || (o->Type >= 87 && o->Type <= 88) ||
         (o->Type == 4 || o->Type == 129)))
        return true;
    if ((gMapManager.WorldActive == WD_57ICECITY ||
              gMapManager.WorldActive == WD_58ICECITY_BOSS) &&
             (o->Type == 30 || o->Type == 31 || o->Type == 76))
        return true;
    if ((gMapManager.IsPKField() || IsDoppelGanger2()) &&
             (o->Type == 16 || o->Type == 67 || o->Type == 68))
        return true;
    if (gMapManager.WorldActive == WD_73NEW_LOGIN_SCENE)
        return true;
    if ((gMapManager.WorldActive == WD_74NEW_CHARACTER_SCENE) &&
             (o->Type == 129 || o->Type == 98))
        return true;
    return false;
}

bool MayRenderDeviasGate(const OBJECT* o, int levelRequirement)
{
    if (gMapManager.WorldActive != WD_2DEVIAS || o->Type != 100)
        return true;
    if (gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK ||
        gCharacterManager.GetBaseClass(Hero->Class) == CLASS_DARK_LORD ||
        gCharacterManager.GetBaseClass(Hero->Class) == CLASS_RAGEFIGHTER)
        levelRequirement = levelRequirement * 2 / 3;
    return CharacterAttribute->Level >= levelRequirement;
}

void RenderLiveWorldObject(OBJECT* o, float range)
{
    const bool visible = WorldObject::ObjectInView(*o, range, TestFrustrum2D);
    if (!UsesSeparateObjectPass(o) && (visible || g_Camera.TopViewEnable) && MayRenderDeviasGate(o, 50))
    {
        SubmitWorldMesh(o);
    }
#ifdef CSK_DEBUG_RENDER_BOUNDINGBOX
    if (visible == true && g_bRenderBoundingBox == true)
    {
        RenderBoundingBox(o);
    }
#endif  // CSK_DEBUG_RENDER_BOUNDINGBOX
}

void RenderWorldObjectBlock(OBJECT_BLOCK* ob, int i, int j, float range, bool special)
{
    if (!ob->Head)
        return;
    const bool inView = g_Camera.TopViewEnable
        || TestFrustrum2D(WorldObject::BlockCenter(i), WorldObject::BlockCenter(j), WorldObject::BlockRadius);
    WorldObject::VisitBlock(*ob, inView, special,
        [](OBJECT& object) { RenderObjectSpecialPass(&object); },
        [range](OBJECT& object) { RenderLiveWorldObject(&object, range); });
}
} // namespace

bool WorldObject::HasSpecialOpaquePass()
{
    return g_Direction.m_CKanturu.IsMayaScene() || gMapManager.WorldActive == WD_51HOME_6TH_CHAR
        || gMapManager.WorldActive == WD_73NEW_LOGIN_SCENE || gMapManager.WorldActive == WD_74NEW_CHARACTER_SCENE
        || IsIceCity() || gMapManager.IsPKField() || IsDoppelGanger2();
}

bool WorldObject::AmbientVisible(const OBJECT& o)
{
    return o.Visible || SpecialOpaqueVisible(&o);
}

void RenderObjects()
{
#ifdef _EDITOR
    RefreshGroundItemEditorSettings();
#endif

    float range = 0.f;
    if (gMapManager.WorldActive == WD_10HEAVEN)
    {
        range = -10.f;
    }

    const bool special = WorldObject::HasSpecialOpaquePass();
    WorldObject::VisitBlocks(ObjectBlock, [range, special](OBJECT_BLOCK& block, int row, int column) {
        RenderWorldObjectBlock(&block, row, column, range, special);
    });
}

void RenderObject_AfterCharacter(OBJECT* o, bool Translate, int Select, int ExtraMon)
{
    if (Calc_RenderObject(o, Translate, Select, ExtraMon) == false)
    {
        return;
    }
    Draw_RenderObject_AfterCharacter(o, Translate, Select, ExtraMon);
}

void Draw_RenderObject_AfterCharacter(OBJECT* o, bool Translate, int Select, int ExtraMon)
{
    BMD* b = &Models[o->Type];

    if ((EditFlag != EDIT_NONE) || (EditFlag == EDIT_NONE && o->HiddenMesh != -2))
    {
        M37Kanturu1st::RenderKanturu1stAfterObjectMesh(o, b);
        M38Kanturu2nd::Render_Kanturu2nd_AfterObjectMesh(o, b);
        M39Kanturu3rd::RenderKanturu3rdAfterObjectMesh(o, b);
        SEASON3A::CGM3rdChangeUp::Instance().RenderAfterObjectMesh(o, b);
        g_CursedTemple->RenderObject_AfterCharacter(o, b);
        SEASON3B::GMNewTown::RenderObjectAfterCharacter(o, b);
        SEASON3C::GMSwampOfQuiet::RenderObjectAfterCharacter(o, b);

        TheMapProcess().RenderAfterObjectMesh(o, b);
    }
}

namespace
{
void RenderSpecialObjectAfterCharacter(OBJECT* o)
{
    if (gMapManager.WorldActive == WD_51HOME_6TH_CHAR && (o->Type == 89) &&
        TestFrustrum2D(o->Position[0] * 0.01f, o->Position[1] * 0.01f, -400.f))
    {
        SubmitAfterCharacterMesh(o);
    }
    else if ((gMapManager.WorldActive == WD_57ICECITY ||
              gMapManager.WorldActive == WD_58ICECITY_BOSS) &&
             o->Type == 76 &&
             TestFrustrum2D(o->Position[0] * 0.01f, o->Position[1] * 0.01f, -600.f))
    {
        SubmitAfterCharacterMesh(o);
    }
    else if (gMapManager.IsPKField() && (o->Type == 16 || o->Type == 67 || o->Type == 68) &&
             TestFrustrum2D(o->Position[0] * 0.01f, o->Position[1] * 0.01f, -600.f))
    {
        SubmitAfterCharacterMesh(o);
    }
    else if (IsDoppelGanger2() && (o->Type == 16 || o->Type == 67 || o->Type == 68) &&
             TestFrustrum2D(o->Position[0] * 0.01f, o->Position[1] * 0.01f, -600.f))
    {
        SubmitAfterCharacterMesh(o);
    }
}

bool UsesSeparateAfterCharacterPass(const OBJECT* o)
{
    if ((gMapManager.WorldActive == WD_51HOME_6TH_CHAR) && (o->Type == 89))
        return true;
    if (IsIceCity() && o->Type == 76)
        return true;
    if (gMapManager.IsPKField() && (o->Type == 16 || o->Type == 67 || o->Type == 68))
        return true;
    if (IsDoppelGanger2() && (o->Type == 16 || o->Type == 67 || o->Type == 68))
        return true;
    return false;
}

void RenderLiveObjectAfterCharacter(OBJECT* o, float range)
{
    const bool visible = WorldObject::ObjectInView(*o, range, TestFrustrum2D);
    if (UsesSeparateAfterCharacterPass(o) || (!visible && !g_Camera.TopViewEnable))
        return;
    if (MayRenderDeviasGate(o, 80))
        SubmitAfterCharacterMesh(o);
}

void RenderAfterCharacterBlock(OBJECT_BLOCK* block, int i, int j, float range)
{
    if (!block->Head)
        return;
    const bool inView = g_Camera.TopViewEnable
        || TestFrustrum2D(WorldObject::BlockCenter(i), WorldObject::BlockCenter(j), WorldObject::BlockRadius);
    if (g_Direction.m_CKanturu.IsMayaScene())
        WorldObject::VisitLive(*block, [](OBJECT& object) {
            if (object.Type == MODEL_STORM3)
                SubmitAfterCharacterMesh(&object);
        });
    const bool special = gMapManager.WorldActive == WD_51HOME_6TH_CHAR || IsIceCity()
        || gMapManager.IsPKField() || IsDoppelGanger2();
    WorldObject::VisitBlock(*block, inView, special,
        [](OBJECT& object) { RenderSpecialObjectAfterCharacter(&object); },
        [range](OBJECT& object) {
            if (object.m_bRenderAfterCharacter)
                RenderLiveObjectAfterCharacter(&object, range);
        });
}
} // namespace

void RenderObjects_AfterCharacter()
{
    if (!(gMapManager.WorldActive == WD_37KANTURU_1ST || gMapManager.WorldActive == WD_38KANTURU_2ND ||
          gMapManager.WorldActive == WD_39KANTURU_3RD || gMapManager.WorldActive == WD_40AREA_FOR_GM ||
          gMapManager.WorldActive == WD_41CHANGEUP3RD_1ST || gMapManager.WorldActive == WD_42CHANGEUP3RD_2ND ||
          gMapManager.IsCursedTemple()

          || gMapManager.WorldActive == WD_51HOME_6TH_CHAR || gMapManager.WorldActive == WD_56MAP_SWAMP_OF_QUIET ||
          IsIceCity() || gMapManager.IsPKField() || IsDoppelGanger1() || IsDoppelGanger2() || IsDoppelGanger3() ||
          IsDoppelGanger4() || IsUnitedMarketPlace()
#ifdef ASG_ADD_MAP_KARUTAN
          || IsKarutanMap()
#endif  // ASG_ADD_MAP_KARUTAN
              ))
        return;

    float range = 0.f;
    if (gMapManager.WorldActive == WD_10HEAVEN)
    {
        range = -10.f;
    }

    WorldObject::VisitBlocks(ObjectBlock, [range](OBJECT_BLOCK& block, int row, int column) {
        RenderAfterCharacterBlock(&block, row, column, range);
    });
}



void UpdateWorldVisibility()
{
    const bool login = gMapManager.WorldActive == WD_73NEW_LOGIN_SCENE;
    const float range = gMapManager.WorldActive == WD_10HEAVEN ? -10.0f : 0.0f;
    WorldObject::VisitBlocks(ObjectBlock, [login, range](OBJECT_BLOCK& block, int row, int column) {
        if (!block.Head)
        {
            block.Visible = false;
            return;
        }
        const bool wasVisible = block.Visible;
        block.Visible = g_Camera.TopViewEnable
            || TestFrustrum2D(WorldObject::BlockCenter(row), WorldObject::BlockCenter(column),
                              WorldObject::BlockRadius);
        if (!block.Visible && !login)
        {
            if (wasVisible)
                WorldObject::VisitLive(block, [](OBJECT& object) { object.Visible = false; });
            return;
        }
        WorldObject::VisitLive(block, [&](OBJECT& object) {
            object.Visible = (block.Visible || g_Camera.TopViewEnable)
                && WorldObject::ObjectInView(object, range, TestFrustrum2D);
            if (login)
                WorldObject::AdvanceLoginFade(object, LoginTerrainVisibility(&object), FPS_ANIMATION_FACTOR);
        });
    });
}
