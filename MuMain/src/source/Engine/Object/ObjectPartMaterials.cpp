// 职责：按装备、特殊变身与材质判断提交原装备网格的各绘制层。
// 入口：RenderPartObjectBody 和两种附加着色路径。
// 上游：世界道具、角色服装、商店与编辑器模型预览。
// 下游：BMD::RenderBody / RenderMesh；层顺序决定透明、镀铬和发光结果。
// 不变量：匹配条件有先后级别；保持材质状态、随机调用和原始绘制顺序。

#include "stdafx.h"

#include "Engine/Object/ZzzObject.h"
#include "Engine/AI/ZzzAI.h"
#include "Engine/Object/ZzzInterface.h"
#include "Core/Globals/_TextureIndex.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzInventory.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Render/Effects/ZzzEffect.h"
#include "Scenes/MainScene.h"
#include "Character/CharacterManager.h"
#include "GameLogic/Social/MonkSystem.h"
#include "Render/Core/RenderConfig.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include "Render/Textures/ZzzTexture.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "GameLogic/Events/w_CursedTemple.h"

namespace
{
bool TryDrawClassicArmorAndEarlyWings(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if ((Type == MODEL_STORM_CROW_ARMOR || Type == MODEL_STORM_CROW_GLOVES || Type == MODEL_STORM_CROW_PANTS ||
         Type == MODEL_STORM_CROW_BOOTS))
    {
        b->RenderBody(RENDER_TEXTURE | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_THUNDER_HAWK_ARMOR || Type == MODEL_THUNDER_HAWK_GLOVES ||
             Type == MODEL_THUNDER_HAWK_PANTS || Type == MODEL_THUNDER_HAWK_BOOTS)
    {
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(0.85f * Light[0], 0.85f * Light[1], 1.2f * Light[2], b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
        VectorCopy(Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_WINGS_OF_DARKNESS)
    {
        Vector(0.8f, 0.6f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, 0.5f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_WING_OF_STORM)
    {
        Vector(1.f, 0.7f, 0.5f, b->BodyLight);
        glColor3fv(b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);

        static float s_iTexAni = 0;
        s_iTexAni += FPS_ANIMATION_FACTOR;
        if (s_iTexAni > 15)
            s_iTexAni = 0;
        float fU = ((int)s_iTexAni / 4) * 0.25f;
        Vector(0.9f, 0.6f, 0.3f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, fU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        return true;
    }

    // 	else if( Type==MODEL_WING+37 )	// 시공날개(법사)
    //     {
    // 		Vector(1.f,1.f,1.f,b->BodyLight);
    // 		b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight,o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
    //     }
    return false;
}

bool TryDrawWingsAndArchangelWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_WING_OF_RUIN)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        glColor3fv(b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        if (!IsWingExtraLayersDisabledDebug())  // DXP-23 diagnostic
        {
            float Luminosity = absf(sinf(WorldTime * 0.001f)) * 0.3f;
            Vector(0.1f + Luminosity, 0.1f + Luminosity, 0.1f + Luminosity, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Luminosity = absf(sinf(WorldTime * 0.001f)) * 0.8f;
            Vector(0.0f + Luminosity, 0.0f + Luminosity, 0.0f + Luminosity, b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_3RDWING_LAYER);
        }
        return true;
    }

    if (Type == MODEL_CAPE_OF_EMPEROR)
    {
        if (b->BodyLight[0] == 1 && b->BodyLight[1] == 1 && b->BodyLight[2] == 1)
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            glColor3fv(b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        else
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            glColor3fv(b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        return true;
    }

    if (Type == MODEL_WINGS_OF_DESPAIR)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        glColor3fv(b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME6, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_WING_OF_DIMENSION)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        glColor3fv(b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawCrossbowsAndRunicWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_DIVINE_SWORD_OF_ARCHANGEL)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_METAL, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      WorldTime * 0.0001f, BITMAP_CHROME);
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DIVINE_STAFF_OF_ARCHANGEL)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_METAL, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      -WorldTime * 0.0001f, BITMAP_CHROME);
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DIVINE_CB_OF_ARCHANGEL)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_METAL, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      -WorldTime * 0.0001f, BITMAP_CHROME);
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DIVINE_SCEPTER_OF_ARCHANGEL)
    {
        b->RenderMesh(0, RENDER_TEXTURE, Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      -WorldTime * 0.0001f, BITMAP_CHROME);
        return true;
    }

    if (Type == MODEL_GREAT_REIGN_CROSSBOW)
    {
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(0.8f * Light[0], 0.f, 0.8f * Light[2], b->BodyLight);
        b->RenderMesh(0, RENDER_LIGHTMAP | RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, -WorldTime * 0.0002f,
                      o->BlendMeshTexCoordV, BITMAP_CHROME);
        VectorCopy(Light, b->BodyLight);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHROME + 1);
        VectorCopy(Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool TryDrawSceptersAndWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_PUMPKIN_OF_LUCK)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_DARK | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, -WorldTime * 0.0002f,
                      o->BlendMeshTexCoordV, BITMAP_CHROME);

        vec3_t vPos, vRelativePos;
        Vector(0.f, 0.f, 0.f, vRelativePos);
        b->TransformPosition(BoneTransform[8], vRelativePos, vPos, true);
        float fLumi = (sinf(WorldTime * 0.004f) + 1.0f) * 0.05f;
        Vector(0.8f + fLumi, 0.8f + fLumi, 0.3f + fLumi, o->Light);
        CreateSprite(BITMAP_LIGHT, vPos, 1.5f, o->Light, o, 0.5f);
        b->TransformPosition(BoneTransform[10], vRelativePos, vPos, true);
        CreateSprite(BITMAP_LIGHT, vPos, 0.5f, o->Light, o, 0.5f);
        b->TransformPosition(BoneTransform[11], vRelativePos, vPos, true);
        CreateSprite(BITMAP_LIGHT, vPos, 0.5f, o->Light, o, 0.5f);
        return true;
    }

    if (o->Type >= MODEL_CHAIN_LIGHTNING_PARCHMENT && o->Type <= MODEL_INNOVATION_PARCHMENT)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.0f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh, BITMAP_ROOLOFPAPER_EFFECT_R);
        return true;
    }

    if (Type == MODEL_RUNE_BLADE && !(RenderType & RENDER_DOPPELGANGER))
    {
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        b->BeginRender(1.f);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(3, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, sinf(WorldTime * 0.01f), 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME | RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      WorldTime * 0.001f, BITMAP_CHROME);

        float Luminosity = sinf(WorldTime * 0.001f) * 0.5f + 0.5f;
        Vector(Light[0] * Luminosity, Light[0] * Luminosity, Light[0] * Luminosity, b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 2, o->BlendMeshLight, WorldTime * 0.0001f,
                      -WorldTime * 0.0005f);
        b->EndRender();
        return true;
    }

    if (Type == MODEL_DRAGON_SPEAR)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, 1, o->BlendMeshLight, WorldTime * 0.0001f, WorldTime * 0.0005f);
        return true;
    }
    return false;
}

bool TryDrawImperialWeaponsAndShields(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_ELEMENTAL_MACE)
    {
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);

        float time       = WorldTime * 0.001f;
        float Luminosity = sinf(time) * 0.5f + 0.3f;
        Vector(Light[0] * Luminosity, Light[0] * Luminosity, Light[0] * Luminosity, b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE, 1.f, 2, o->BlendMeshLight, time, -WorldTime * 0.0005f);
        return true;
    }

    if (Type == MODEL_DARK_HORSE_ITEM)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        Vector(0.8f, 0.4f, 0.1f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DARK_RAVEN_ITEM)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        Vector(0.3f, 0.8f, 1.f, b->BodyLight);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_BATTLE_SCEPTER)
    {
        o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.6f + 0.4f;
        b->BeginRender(1.f);
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh);
        b->EndRender();
        return true;
    }

    if (Type == MODEL_MASTER_SCEPTER)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        Vector(0.1f, 0.3f, 1.f, b->BodyLight);
        o->BlendMesh      = 0;
        o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.6f + 0.4f;
        b->RenderMesh(0, RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(0.6f, 0.8f, 1.f, b->BodyLight);
        o->BlendMesh      = 1;
        o->BlendMeshLight = 1.f;
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      WorldTime * 0.0003f, BITMAP_CHROME);
        return true;
    }
    return false;
}

bool TryDrawCastleQuestItems(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_FLAMBERGE)
    {
        //b->RenderBody( RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 5 );

        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        o->BlendMesh = 1;
        Vector(1.f, 0.f, 0.2f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(4, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        float fV;
        fV = (((int)(WorldTime * 0.05) % 16) / 4) * 0.25f;
        b->RenderMesh(5, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 5, o->BlendMeshLight, o->BlendMeshTexCoordU, fV);
        return true;
    }

    if (Type == MODEL_SWORD_BREAKER)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_IMPERIAL_SWORD)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        o->BlendMesh      = 1;
        o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.6f + 0.4f;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_FROST_MACE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DEADLY_STAFF)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        o->BlendMesh      = 1;
        o->BlendMeshLight = 1.f;
        Vector(1.f, 0.5f, 0.5f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawCondorUpgradeItems(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_IMPERIAL_STAFF)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        o->BlendMesh      = 0;
        o->BlendMeshLight = fabs(sinf(WorldTime * 0.001f)) + 0.1f;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_SOCKETSTAFF);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_SOCKETSTAFF);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_SOCKETSTAFF);
        return true;
    }

    if (Type == MODEL_STAFF + 32)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CRIMSONGLORY)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_SALAMANDER_SHIELD)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_FROST_BARRIER)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        o->BlendMesh      = 2;
        o->BlendMeshLight = absf((sinf(WorldTime * 0.001f)));
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawGuardianShiled(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_GUARDIAN_SHILED)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CROSS_SHIELD)
    {
        glColor3f(1.f, 1.f, 1.f);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->StreamMesh = 1;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, -(int)WorldTime % 2000 * 0.0005f);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type >= MODEL_POTION + 55 && Type <= MODEL_POTION + 57)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME2, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_OLD_SCROLL)
    {
        float sine = float(sinf(WorldTime * 0.002f) * 0.3f) + 0.7f;
        b->RenderBody(RenderType, 0.7f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 4, sine, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 0);
        return true;
    }

    if (o->Type == MODEL_ILLUSION_SORCERER_COVENANT)
    {
        float sine = float(sinf(WorldTime * 0.00004f) * 0.15f) + 0.5f;
        b->RenderBody(RenderType, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0);
        // The third argument is the blend-mesh index (int). This was `0.5f`,
        // which truncates to mesh 0 -- the same mesh MODEL_SCROLL_OF_BLOOD
        // uses for the same call shape. The literal was copied from the `+ 0.5f`
        // on the sine line above; spelling the truncation out keeps the
        // behaviour identical and stops the float->int narrowing there.
        b->RenderBody(RenderType, 1.f, 0, sine, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 1);
        return true;
    }

    if (o->Type == MODEL_SCROLL_OF_BLOOD)
    {
        float sine = float(sinf(WorldTime * 0.002f) * 0.3f) + 0.7f;
        b->RenderBody(RenderType, 0.7f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, sine, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, 1);
        return true;
    }
    return false;
}

bool TryDrawPotion64(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_POTION + 64)
    {
        float fLumi = (sinf(WorldTime * 0.001f) + 1.5f) * 0.25f;

        float PlaySpeed = 0.f;
        PlaySpeed       = b->Actions[b->CurrentAction].PlaySpeed;

        b->PlayAnimation(&o->AnimationFrame, &o->PriorAnimationFrame, &o->PriorAction, 2.f / 7.f, o->Position,
                         o->Angle);
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight * 1.5f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight / 4.0f, WorldTime * 0.005f,
                      -WorldTime * 0.005f, 0);

        vec3_t Light;
        vec3_t vRelativePos, vWorldPos;
        Vector(0.f, 0.f, 0.f, vRelativePos);
        Vector(1.f, 0.f, 0.0f, Light);

        b->TransformPosition(BoneTransform[1], vRelativePos, vWorldPos, true);
        CreateSprite(BITMAP_LIGHT, vWorldPos, 3.f, Light, o, 0.f);
        return true;
    }

    if (o->Type == MODEL_FLAME_OF_CONDOR)
    {
        b->RenderBody(RENDER_TEXTURE, 0.9, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_FEATHER_OF_CONDOR)
    {
        b->RenderBody(RENDER_TEXTURE, 0.9, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_FLAME_OF_DEATH_BEAM_KNIGHT)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_ITEM_EFFECT_DBSTONE_R);
        return true;
    }

    if (o->Type == MODEL_HORN_OF_HELL_MAINE)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_ITEM_EFFECT_HELLHORN_R);
        return true;
    }

    if (o->Type == MODEL_FEATHER_OF_DARK_PHOENIX)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_ITEM_EFFECT_PFEATHER_R);
        return true;
    }
    return false;
}

bool TryDrawEyeOfAbyssal(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Type == MODEL_EYE_OF_ABYSSAL)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.4f;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_ITEM_EFFECT_DEYE_R);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 0.2f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type >= MODEL_HELPER + 46 && Type <= MODEL_HELPER + 48)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FREETICKET_R);
        return true;
    }

    if (Type == MODEL_POTION + 54)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHAOSCARD_R);
        return true;
    }

    if (Type == MODEL_POTION + 58)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM1_R);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_POTION + 59)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM2_R);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_POTION + 60)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM3_R);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawPotion61(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_POTION + 61)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM4_R);
        return true;
    }

    if (Type == MODEL_POTION + 62)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM5_R);
        return true;
    }

    if (o->Type == MODEL_POTION + 53)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_LUCKY_CHARM_EFFECT53);
        return true;
    }

    if (o->Type == MODEL_HELPER + 43 || o->Type == MODEL_HELPER + 93)
    {
        float fLumi = (sinf(WorldTime * 0.001f) + 1.5f) * 0.25f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_LUCKY_SEAL_EFFECT43);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_HELPER + 44 || o->Type == MODEL_HELPER + 94 || o->Type == MODEL_HELPER + 116)
    {
        float fLumi = (sinf(WorldTime * 0.001f) + 1.5f) * 0.25f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_LUCKY_SEAL_EFFECT44);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_HELPER + 45)
    {
        float fLumi = (sinf(WorldTime * 0.001f) + 1.5f) * 0.25f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_LUCKY_SEAL_EFFECT45);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawPotion70(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Type >= MODEL_POTION + 70 && o->Type <= MODEL_POTION + 71)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME4, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type >= MODEL_POTION + 72 && o->Type <= MODEL_POTION + 77)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_HELPER + 59)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type >= MODEL_HELPER + 54 && o->Type <= MODEL_HELPER + 58)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type >= MODEL_POTION + 78 && o->Type <= MODEL_POTION + 82)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_HELPER + 60)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_HELPER + 61)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FREETICKET_R);
        return true;
    }

    if (o->Type == MODEL_POTION + 83)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM5_R);
        return true;
    }
    return false;
}

bool TryDrawPotion145(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Type == MODEL_POTION + 145)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM7);
        return true;
    }

    if (o->Type == MODEL_POTION + 146)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM8);
        return true;
    }

    if (o->Type == MODEL_POTION + 147)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM9);
        return true;
    }

    if (o->Type == MODEL_POTION + 148)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM10);
        return true;
    }

    if (o->Type == MODEL_POTION + 149)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM11);
        return true;
    }

    if (o->Type == MODEL_POTION + 150)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_RAREITEM12);
        return true;
    }

    if (Type == MODEL_HELPER + 125)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_DOPPLEGANGGER_FREETICKET);
        return true;
    }
    return false;
}

bool TryDrawHelper126(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_HELPER + 126)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_BARCA_FREETICKET);
        return true;
    }

    if (Type == MODEL_HELPER + 127)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_BARCA7TH_FREETICKET);
        return true;
    }

    if (Type == MODEL_POTION + 91)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_CHARACTERCARD_R);
        return true;
    }

    if (Type == MODEL_POTION + 92)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_NEWCHAOSCARD_GOLD_R);
        return true;
    }

    if (Type == MODEL_POTION + 93)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_NEWCHAOSCARD_RARE_R);
        return true;
    }

    if (Type == MODEL_POTION + 95)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, 1);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_NEWCHAOSCARD_MINI_R);
        return true;
    }
    return false;
}

bool TryDrawPotion94(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_POTION + 94)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CHERRY_BLOSSOM_PLAYBOX)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CHERRY_BLOSSOM_WINE)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CHERRY_BLOSSOM_RICE_CAKE)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CHERRY_BLOSSOM_FLOWER_PETAL)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_POTION + 88)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_POTION + 89)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_GOLDEN_CHERRY_BLOSSOM_BRANCH)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type >= MODEL_HELPER + 62 && Type <= MODEL_HELPER + 63)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type >= MODEL_POTION + 97 && Type <= MODEL_POTION + 98)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool TryDrawPotion96(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_POTION + 96)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.5f) * 0.5f;

        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_DEMON)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_SPIRIT_OF_GUARDIAN)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_GREAT_SCEPTER && !(RenderType & RENDER_DOPPELGANGER))
    {
        float Luminosity = WorldTime * 0.0005f;

        o->HiddenMesh     = 2;
        o->BlendMesh      = 2;
        o->BlendMeshLight = 1.f;
        b->BeginRender(1.f);
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(2, RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, Luminosity, Luminosity);
        b->EndRender();
        return true;
    }

    if (Type == MODEL_LORD_SCEPTER)
    {
        o->BlendMeshLight     = 1.f;
        o->BlendMeshTexCoordU = WorldTime * 0.0008f;
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        o->BlendMeshLight = sinf(WorldTime * 0.001f) * 0.3f + 0.7f;
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, Alpha, 0, o->BlendMeshLight, 0.f, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_KNIGHT_BLADE)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        float Luminosity = sinf(WorldTime * 0.0008f) * 0.7f + 0.5f;
        b->RenderMesh(2, RENDER_TEXTURE, Alpha, 2, Luminosity, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        //. 날
        glColor3f(0.43f, 0.14f, 0.6f);

        b->RenderMesh(3, RENDER_BRIGHT | RENDER_CHROME, Alpha, 3, o->BlendMeshLight, WorldTime * 0.0001f,
                      WorldTime * 0.0005f);
        glColor3f(1.f, 1.f, 1.f);
        return true;
    }
    return false;
}

bool TryDrawDarkReignBlade(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_DARK_REIGN_BLADE)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, 0, o->BlendMeshLight, WorldTime * 0.0005f, WorldTime * 0.0005f);
        o->HiddenMesh = 0;
        b->StreamMesh = 1;
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, WorldTime * 0.0005f);
        b->StreamMesh = -1;
        return true;
    }

    if (Type == MODEL_HURRICANE_ARMOR || Type == MODEL_HURRICANE_GLOVES || Type == MODEL_HURRICANE_PANTS ||
             Type == MODEL_HURRICANE_BOOTS)
    {
        float  Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(Light[0] * 0.3f, Light[1] * 0.8f, Light[1] * 1.f, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh, BITMAP_CHROME + 1);
        VectorCopy(Light, b->BodyLight);
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_SYLPH_WIND_BOW || Type == MODEL_GRAND_VIPER_STAFF || Type == MODEL_SOLEIL_SCEPTER ||
             Type == MODEL_BONE_BLADE)
    {
        b->BeginRender(1.0f);

        b->StreamMesh = 0;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        if (Type == MODEL_BONE_BLADE)
        {
            b->BodyLight[0] = 1.0f;
            b->BodyLight[1] = 0.7f;
            b->BodyLight[2] = 0.4f;
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          (int)WorldTime % 4000 * 0.0004f - 0.7f, o->BlendMeshTexCoordV, BITMAP_CHROME7);
            b->BodyLight[0] = 0.7f;
            b->BodyLight[1] = 0.7f;
            b->BodyLight[2] = 0.7f;
        }
        else if (Type == MODEL_GRAND_VIPER_STAFF)
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          (int)WorldTime % 2000 * 0.0002f - 0.3f, (int)WorldTime % 2000 * 0.0002f - 0.3f,
                          BITMAP_CHROME_ENERGY);
        else
            b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          (int)WorldTime % 4000 * 0.0002f - 0.3f, (int)WorldTime % 4000 * 0.0002f - 0.3f,
                          BITMAP_CHROME6);
        b->StreamMesh = -1;

        b->EndRender();
        return true;
    }
    return false;
}

bool TryDrawExplosionBlade(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_EXPLOSION_BLADE)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);

        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordU);
        float Luminosity = sinf(WorldTime * 0.0015f) * 0.03f + 0.3f;
        Vector(Luminosity, Luminosity, Luminosity + 0.1f, b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, -2, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordU);

        const float fBladeAlpha = 0.5f;
        Vector(0.4f, 0.4f, 0.8f, b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE, fBladeAlpha, -2, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordU);
        return true;
    }

    if (Type == MODEL_SYLPHID_RAY_ARMOR)
    {
        if (b->HideSkin == true)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_SYLPHID_RAY_PANTS)
    {
        if (b->HideSkin == true)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_SWORD_DANCER)
    {
        o->HiddenMesh = 1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, 0.5f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_LAVA);
        b->RenderMesh(1, RENDER_TEXTURE, 0.7f, 1, o->BlendMeshLight, o->BlendMeshTexCoordU, WorldTime * 0.0009f);
        return true;
    }

    if (Type == MODEL_SHINING_SCEPTER)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawAlbatrossBow(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_ALBATROSS_BOW)
    {
        o->HiddenMesh = 1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, 1.0f, 1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME5, 0.5f, -1, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_PLATINA_STAFF)
    {
        o->HiddenMesh = 1;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, 1.0f, 1, o->BlendMeshLight, WorldTime * 0.0009f,
                      WorldTime * 0.0009f);
        return true;
    }

    if (Type == MODEL_IRIS_ARMOR)
    {
        if (b->HideSkin == true)
        {
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_IRIS_PANTS)
    {
        if (b->HideSkin == true)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_IRIS_GLOVES)
    {
        if (b->HideSkin == true)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }
    return false;
}

bool TryDrawMisteryHelm(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (MODEL_MISTERY_HELM <= Type && MODEL_LILIUM_HELM >= Type && !(RenderType & RENDER_DOPPELGANGER))
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            int anMesh[6] = {2, 1, 0, 2, 1, 2};
            b->RenderMesh(anMesh[Type - (MODEL_MISTERY_HELM)], RENDER_TEXTURE, o->Alpha, o->BlendMesh,
                          o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (MODEL_MISTERY_ARMOR <= Type && MODEL_LILIUM_ARMOR >= Type && !(RenderType & RENDER_DOPPELGANGER))
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            int nTexture = Type - (MODEL_MISTERY_ARMOR);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_INVEN_ARMOR + nTexture);
            for (int i = 1; i < b->NumMeshs; ++i)
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (MODEL_MISTERY_PANTS <= Type && MODEL_LILIUM_PANTS >= Type && !(RenderType & RENDER_DOPPELGANGER))
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            int nTexture = Type - (MODEL_MISTERY_PANTS);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_INVEN_PANTS + nTexture);
            for (int i = 1; i < b->NumMeshs; ++i)
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (MODEL_LILIUM_GLOVES == Type)
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    return false;
}

bool TryDrawCharacterServiceCards(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
#ifdef PBG_ADD_CHARACTERCARD

    if (MODEL_HELPER + 97 == Type || MODEL_HELPER + 98 == Type || MODEL_POTION + 91 == Type)
    {
        float fLumi   = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.4f;
        int   _R_Type = 0;
        switch (Type)
        {
            case MODEL_HELPER + 97:
                _R_Type = BITMAP_CHARACTERCARD_R_MA;
                break;
            case MODEL_HELPER + 98:
                _R_Type = BITMAP_CHARACTERCARD_R_DA;
                break;
            case MODEL_POTION + 91:
                _R_Type = BITMAP_CHARACTERCARD_R;
                break;
            default:
                break;
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, _R_Type);
        return true;
    }

#endif  //PBG_ADD_CHARACTERCARD
#ifdef PBG_ADD_CHARACTERSLOT

    if (MODEL_HELPER + 99 == Type)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

#endif  //PBG_ADD_CHARACTERSLOT
    return false;
}

void DrawFaithArmor(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    int nTexture = 0;
    switch (Type)
    {
        case MODEL_FAITH_ARMOR:
            nTexture = BITMAP_SKIN_ARMOR_DEVINE;
            break;
        case MODEL_FAITH_PANTS:
            nTexture = BITMAP_SKIN_PANTS_DEVINE;
            break;
        case MODEL_ARMOR + 53:
            nTexture = BITMAP_SKIN_ARMOR_SUCCUBUS;
            break;
        case MODEL_PANTS + 53:
            nTexture = BITMAP_SKIN_PANTS_SUCCUBUS;
            break;
    }
    if (b->HideSkin)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, nTexture);
        for (int i = 1; i < b->NumMeshs; ++i)
        {
            b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
    }
    else
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
}

void DrawSeedSphereFire1(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);

    int iCategoryIndex = (Type - (MODEL_SEED_SPHERE_FIRE_1)) % 6 + 1;
    switch (iCategoryIndex)
    {
        case 1:  // 0~9
            Vector(0.9f, 0.1f, 0.2f, b->BodyLight);
            break;
        case 2:  // 10~15
            Vector(0.4f, 0.5f, 1.0f, b->BodyLight);
            break;
        case 3:  // 16~20
            Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
            break;
        case 4:  // 21~28
            Vector(0.4f, 1.0f, 0.6f, b->BodyLight);
            break;
        case 5:  // 29~33
            Vector(1.0f, 0.8f, 0.4f, b->BodyLight);
            break;
        case 6:  // 34~40
            Vector(1.0f, 0.4f, 1.0f, b->BodyLight);
            break;
    }
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, 1);
    b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, 1);
}

void DrawCursedtempleAlliedPlayer(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  1);

    if (g_isCharacterBuff(o, eDeBuff_CursedTempleRestraint) || g_isCharacterBuff(o, eBuff_CursedTempleProdection))
    {
        vec3_t vRelativePos, vtaWorldPos, Light;
        Vector(0.4f, 0.4f, 0.8f, Light);
        Vector(0.f, 0.f, 0.f, vRelativePos);

        if (g_isCharacterBuff(o, eDeBuff_CursedTempleRestraint))
        {
            float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
            b->RenderMesh(1, RENDER_TEXTURE, 0.4f + Luminosity, 0, o->BlendMeshLight * Luminosity,
                          -WorldTime * 0.0005f, WorldTime * 0.0005f);
        }

        int boneindex[15] = {1, 2, 17, 18, 19, 20, 44, 25, 27, 34, 37, 3, 5, 10, 12};

        for (int j = 0; j < 15; ++j)
        {
            b->TransformPosition(o->BoneTransform[boneindex[j]], vRelativePos, vtaWorldPos, true);
            CreateSprite(BITMAP_LIGHT, vtaWorldPos, 1.3f, Light, o);
        }
    }

    if (o->m_pCloth == NULL)
    {
        int   iTex   = BITMAP_CURSEDTEMPLE_ALLIED_PHYSICSCLOTH;
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(o, 19, 0.0f, 8.0f, 0.0f, 10, 10, 140.0f, 140.0f, iTex, iTex,
                         PCT_CURVED | PCT_SHORT_SHOULDER | PCT_MASK_ALPHA);
        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = 1;
    }
    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;
    if (pCloth)
    {
        float Flag = 0.005f;

        if (g_isCharacterBuff(o, eDeBuff_Stun) || g_isCharacterBuff(o, eDeBuff_Sleep))
        {
            Flag = 0.0f;
        }

        for (int k = 0; k < o->m_byNumCloth; ++k)
        {
            if (pCloth[k].Move2(Flag, 5) == FALSE)
            {
                DeleteCloth(NULL, o);
            }
            else
            {
                pCloth[k].Render();
            }
        }
    }
}

void DrawCursedtempleIllusionPlayer(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  2);

    if (g_isCharacterBuff(o, eDeBuff_CursedTempleRestraint) || g_isCharacterBuff(o, eBuff_CursedTempleProdection))
    {
        vec3_t vRelativePos, vtaWorldPos, Light;
        Vector(0.4f, 0.4f, 0.8f, Light);
        Vector(0.f, 0.f, 0.f, vRelativePos);

        if (g_isCharacterBuff(o, eDeBuff_CursedTempleRestraint))
        {
            float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
            b->RenderMesh(2, RENDER_TEXTURE, 0.4f + Luminosity, 0, o->BlendMeshLight * Luminosity,
                          -WorldTime * 0.0005f, WorldTime * 0.0005f);
        }

        int boneindex[15] = {1, 2, 17, 18, 19, 20, 44, 25, 27, 34, 37, 3, 5, 10, 12};

        for (int j = 0; j < 15; ++j)
        {
            b->TransformPosition(o->BoneTransform[boneindex[j]], vRelativePos, vtaWorldPos, true);
            CreateSprite(BITMAP_LIGHT, vtaWorldPos, 1.3f, Light, o);
        }
    }

    if (o->m_pCloth == NULL)
    {
        int   iTex   = BITMAP_CURSEDTEMPLE_ILLUSION_PHYSICSCLOTH;
        auto* pCloth = new CPhysicsCloth[2];
        pCloth[0].Create(o, 20, -4.0f, 5.0f, 0.0f, 10, 20, 17.0f, 100.0f, iTex, iTex,
                         PCT_SHAPE_HALLOWEEN | PCT_ELASTIC_HALLOWEEN | PCT_MASK_ALPHA);
        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = 1;
    }
    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;
    if (pCloth)
    {
        float Flag = 0.005f;

        if (g_isCharacterBuff(o, eDeBuff_Stun) || g_isCharacterBuff(o, eDeBuff_Sleep))
        {
            Flag = 0.0f;
        }

        for (int k = 0; k < o->m_byNumCloth; ++k)
        {
            if (pCloth[k].Move2(Flag, 5) == FALSE)
            {
                DeleteCloth(NULL, o);
            }
            else
            {
                pCloth[k].Render();
            }
        }
    }
}

void EmitHalloweenHeadLight(BMD* b, OBJECT* o, vec3_t vPos, vec3_t vLight)
{
    Vector(1.f, 1.f, 1.f, vLight);
    vec3_t vRelativePos;
    Vector(6.f, 6.f, 0.f, vRelativePos);
    VectorCopy(o->Position, b->BodyOrigin);
    b->TransformPosition(o->BoneTransform[20], vRelativePos, vPos, true);
    vPos[2] += 36.f;
    if (rand_fps_check(2))
    {
        CreateParticle(BITMAP_TRUE_FIRE, vPos, o->Angle, vLight, 8, 0.5f, o);
    }
    CreateParticleFpsChecked(BITMAP_TRUE_FIRE, vPos, o->Angle, vLight, 9, 0.5f, o);

    vPos[2] -= 5.0f;
    float fLumi;
    fLumi = (float)(rand() % 5 + 10) * 0.1f;
    Vector(fLumi + 0.5f, fLumi * 0.3f + 0.1f, 0.f, vLight);
    CreateSprite(BITMAP_LIGHT, vPos, 1.0f + fLumi * 0.1f, vLight, o);

    if (rand_fps_check(8))
    {
        vPos[2] -= 10.0f;
        fLumi     = (float)(rand() % 100) * 0.01f;
        vLight[0] = fLumi;
        fLumi     = (float)(rand() % 100) * 0.01f;
        vLight[1] = fLumi;
        fLumi     = (float)(rand() % 100) * 0.01f;
        vLight[2] = fLumi;
        CreateParticle(BITMAP_SHINY, vPos, o->Angle, vLight, 4, 0.8f);
    }
}

void AnimateHalloweenPulse(BMD* b, OBJECT* o, vec3_t vPos, vec3_t vLight, int firstPulseFrame, int finalPulseFrame)
{
    float fLumi;
    int iAnimationFrame = (int)o->AnimationFrame;

    if (iAnimationFrame == firstPulseFrame || iAnimationFrame == finalPulseFrame)
    {
        Vector(1.f, 1.f, 1.f, vLight);
        vPos[2] -= 20.f;
        CreateParticleFpsChecked(BITMAP_SPARK + 2, vPos, o->Angle, vLight, 0, 0.6f);
        CreateParticleFpsChecked(BITMAP_SPARK + 2, vPos, o->Angle, vLight, 0, 0.6f);
        for (int i = 0; i < 20; ++i)
        {
            fLumi     = (float)(rand() % 100) * 0.01f;
            vLight[0] = fLumi;
            fLumi     = (float)(rand() % 100) * 0.01f;
            vLight[1] = fLumi;
            fLumi     = (float)(rand() % 100) * 0.01f;
            vLight[2] = fLumi;
            CreateParticleFpsChecked(BITMAP_SHINY, vPos, o->Angle, vLight, 4, 0.8f);
        }
        o->m_iAnimation++;
    }

    if (o->m_iAnimation >= 40 && iAnimationFrame == finalPulseFrame)
    {
        Vector(1.f, 1.f, 1.f, vLight);
        CreateEffect(MODEL_HALLOWEEN_EX, vPos, o->Angle, vLight, 0);
        vPos[2] -= 40.f;
        CreateParticleFpsChecked(BITMAP_SPARK + 2, vPos, o->Angle, vLight, 1);
        SetAction(o, PLAYER_SHOCK);
        SendRequestAction(*o, PLAYER_SHOCK);
        o->m_iAnimation = 0;
    }

    float fStageG, fStageB;
    fStageG = 0.8f - ((o->m_iAnimation / 40.f) * 0.8f);
    if (fStageG < 0.2f)
    {
        fStageG = 0.2f;
    }
    fStageB = 0.8f - ((o->m_iAnimation / 40.f) * 0.9f);
    if (fStageB < 0.1f)
    {
        fStageB = 0.1f;
    }
    VectorCopy(b->BodyLight, vLight);
    Vector(1.f, fStageG, fStageB, b->BodyLight);
    b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    VectorCopy(vLight, b->BodyLight);
}

void UpdateHalloweenCloth(OBJECT* o)
{
    if (o->m_pCloth == NULL)
    {
        int   iTex   = BITMAP_ROBE + 3;
        auto* pCloth = new CPhysicsCloth[1];
        pCloth[0].Create(o, 19, 0.0f, 10.0f, 0.0f, 10, 20, 30.0f, 200.0f, iTex, iTex,
                         PCT_SHAPE_HALLOWEEN | PCT_ELASTIC_HALLOWEEN | PCT_MASK_ALPHA);
        o->m_pCloth     = (void*)pCloth;
        o->m_byNumCloth = 1;
    }
    auto* pCloth = (CPhysicsCloth*)o->m_pCloth;
    if (pCloth)
    {
        if (pCloth[0].Move2(0.005f, 5) == FALSE)
        {
            DeleteCloth(NULL, o);
        }
        else
        {
            pCloth[0].Render();
        }
    }
}

void DrawHalloween(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

    vec3_t headPosition;
    vec3_t pulseLight;
    EmitHalloweenHeadLight(b, o, headPosition, pulseLight);
    switch (o->CurrentAction)
    {
        case PLAYER_JACK_1:
            AnimateHalloweenPulse(b, o, headPosition, pulseLight, 2, 9);
            break;
        case PLAYER_JACK_2:
            AnimateHalloweenPulse(b, o, headPosition, pulseLight, 10, 19);
            break;
    }
    UpdateHalloweenCloth(o);
}

void DrawXmasEventChangeGirl(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

    int        iAnimationFrame      = (int)o->AnimationFrame;
    static int iPriorAnimationFrame = 0;

    if (o->CurrentAction == PLAYER_SANTA_1)
    {
        if (iAnimationFrame == 4 || iAnimationFrame == 8 || iAnimationFrame == 12)
        {
            int    iEffectType = rand() % 4 + MODEL_XMAS_EVENT_BOX;
            vec3_t vPos;
            vec3_t vLight;
            Vector(1.f, 1.f, 1.f, vLight);
            VectorCopy(o->Position, vPos);
            vPos[2] += 230.f;
            for (int i = 0; i < 2; ++i)
            {
                CreateEffectFpsChecked(iEffectType, vPos, o->Angle, o->Light);
                CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, o->Light, 20, 1.f);
            }
            for (int i = 0; i < 5; ++i)
            {
                CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 20, 1.f);
            }
        }
        if (iAnimationFrame >= 19 && iPriorAnimationFrame != iAnimationFrame)
        {
            o->m_iAnimation++;
        }
    }
    else if (o->CurrentAction == PLAYER_SANTA_2)
    {
        vec3_t vPos, vLight;
        VectorCopy(o->Position, vPos);
        vPos[2] += 230;
        Vector(1.f, 1.f, 1.f, vLight);
        CreateParticleFpsChecked(BITMAP_SPARK + 1, vPos, o->Angle, vLight, 20, 1.f);
        CreateParticleFpsChecked(BITMAP_SMOKE, vPos, o->Angle, vLight, 4, 2.0f);
        if (rand_fps_check(6))
        {
            CreateParticle(BITMAP_SNOW_EFFECT_1, vPos, o->Angle, vLight, 0, 0.3f);
        }
        if (rand_fps_check(3))
        {
            CreateParticle(BITMAP_SNOW_EFFECT_2, vPos, o->Angle, vLight, 0, 0.5f);
        }

        if (iAnimationFrame >= 14 && iPriorAnimationFrame != iAnimationFrame)
        {
            o->m_iAnimation++;
            DeleteEffect(MODEL_XMAS_EVENT_ICEHEART, NULL);
            DeleteParticle(BITMAP_DS_EFFECT);
            DeleteParticle(BITMAP_LIGHT);
        }
    }

    iPriorAnimationFrame = iAnimationFrame;
}

void DrawGmCharacter(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    o->HiddenMesh = 2;
    b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV, o->HiddenMesh);
    b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                  o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

    vec3_t vRelativePos, vPos, vLight, vLight2;
    float  fLight;
    fLight = sinf(WorldTime * 0.08f) * 0.2f + 0.2f;

    Vector(0.f, 0.3f, 1.2f, vLight);
    Vector(0.3f + fLight, 0.f + fLight, 0.1f + fLight, vLight2);

    Vector(0.f, 0.f, -7.5f, vRelativePos);
    b->TransformPosition(o->BoneTransform[26], vRelativePos, vPos, true);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.9f, vLight, o, -WorldTime * 0.08f);
    CreateSprite(BITMAP_LIGHT + 3, vPos, 0.8f, vLight2, o, WorldTime * 0.3f);

    Vector(0.f, 0.f, 7.5f, vRelativePos);
    b->TransformPosition(o->BoneTransform[35], vRelativePos, vPos, true);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.9f, vLight, o, WorldTime * 0.08f);
    CreateSprite(BITMAP_LIGHT + 3, vPos, 0.8f, vLight2, o, -WorldTime * 0.3f);

    Vector(-5.f, 2.5f, 0.f, vRelativePos);
    b->TransformPosition(o->BoneTransform[5], vRelativePos, vPos, true);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.9f, vLight, o, -WorldTime * 0.08f);
    CreateSprite(BITMAP_LIGHT + 3, vPos, 0.8f, vLight2, o, WorldTime * 0.3f);

    b->TransformPosition(o->BoneTransform[12], vRelativePos, vPos, true);
    CreateSprite(BITMAP_SHINY + 1, vPos, 0.9f, vLight, o, -WorldTime * 0.08f);
    CreateSprite(BITMAP_LIGHT + 3, vPos, 0.8f, vLight2, o, WorldTime * 0.3f);
}

#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
void DrawHelper130(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    Vector(1.f, 1.f, 1.f, b->BodyLight);
    glColor3fv(b->BodyLight);
    b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    float Luminosity = absf(sinf(WorldTime * 0.001f)) * 0.3f;
    Vector(0.1f + Luminosity, 0.1f + Luminosity, 0.1f + Luminosity, b->BodyLight);
    b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                  o->BlendMeshTexCoordV);
    Luminosity = absf(sinf(WorldTime * 0.001f)) * 0.8f;
    Vector(0.0f + Luminosity, 0.0f + Luminosity, 0.0f + Luminosity, b->BodyLight);

    switch (Type)
    {
        case MODEL_HELPER + 130:
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_ORK_CHAM_LAYER_R);
            break;
        case MODEL_HELPER + 131:
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_MAPLE_CHAM_LAYER_R);
            break;
        case MODEL_HELPER + 132:
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_GOLDEN_ORK_CHAM_LAYER_R);
            break;
        case MODEL_HELPER + 133:
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_GOLDEN_MAPLE_CHAM_LAYER_R);
            break;
        default:
            break;
    }
}
#endif

void DrawItem(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    bool bHide  = false;
    int  nIndex = 0;
    if (Type == MODEL_HELM + 65)
        nIndex = 2;
    else if (Type == MODEL_HELM + 70)
        nIndex = 1;
    if (nIndex > 0)
        bHide = true;

    if (bHide)
    {
        b->RenderMesh(nIndex, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
    }
    else if (b->HideSkin)
    {
        if (Type == MODEL_ARMOR + 65)
            nIndex = BITMAP_INVEN_ARMOR + 6;
        else if (Type == MODEL_ARMOR + 70)
            nIndex = BITMAP_INVEN_ARMOR + 7;
        else if (Type == MODEL_PANTS + 65)
            nIndex = BITMAP_INVEN_PANTS + 6;
        else if (Type == MODEL_PANTS + 70)
            nIndex = BITMAP_INVEN_PANTS + 7;

        if (nIndex > 0)
        {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, nIndex);
            for (int i = 1; i < b->NumMeshs; ++i)
                b->RenderMesh(i, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
    }
    else
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
    }
}

bool TryDrawFaithArmorAndHelms(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_FAITH_ARMOR || Type == MODEL_FAITH_PANTS || Type == MODEL_ARMOR + 53 ||
             Type == MODEL_PANTS + 53)
    {
        DrawFaithArmor(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (Type == MODEL_SERAPHIM_HELM)
    {
        if (b->HideSkin == true)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_SERAPHIM_ARMOR)
    {
        if (b->HideSkin == true)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_FAITH_HELM)
    {
        if (b->HideSkin == true)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }
    return false;
}

bool TryDrawFaithWeaponsAndQuestMap(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_HELM + 53)
    {
        if (b->HideSkin == true)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (Type == MODEL_BEUROBA)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(5, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, 0.4f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, 0.8f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_STRYKER_SCEPTER)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(5, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(6, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, 0.5f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawSiegeWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_ARROW_VIPER_BOW)
    {
        float Luminosity = sinf(WorldTime * 0.002f) * 0.3f + 0.5f;
        b->BeginRender(1.f);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(6, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE, 1.f, 3, Luminosity, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(4, RENDER_TEXTURE, 1.f, 4, Luminosity, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        glColor3f(1.f, 1.f, 1.f);
        b->RenderMesh(5, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        b->EndRender();
        return true;
    }

    if (Type == MODEL_LOST_MAP)
    {
        glColor3f(1.f, 1.f, 1.f);
        Models[o->Type].StreamMesh = 1;
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, WorldTime * 0.0005f);
        Models[o->Type].StreamMesh = -1;
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_SYMBOL_OF_KUNDUN)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->StreamMesh = 1;
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, WorldTime * 0.0005f);
        b->StreamMesh = -1;

        Vector(1.f, 0.5f, 0.f, b->BodyLight);
        static float fMeshLight = 0.500f;
        static float fAdd       = 0.01f;
        if (fMeshLight > 1.f)
        {
            fMeshLight = 1.00f;
            fAdd       = -0.01f;
        }
        if (fMeshLight < 0.01f)
        {
            fMeshLight = 0.01f;
            fAdd       = 0.01f;
        }
        b->RenderMesh(2, RENDER_TEXTURE, 1.0f, 2, fMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        fMeshLight += fAdd;

        glColor3f(1.f, 1.f, 1.f);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, 0.3f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawGuardianAndSiegeConsumables(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_STAFF_OF_KUNDUN)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, Alpha, 1, 0.2f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        glColor3f(1.f, 1.f, 1.f);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 0, sinf(WorldTime * 0.005f), o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_CHROME4 | RENDER_BRIGHT, Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_DEMONIC_STICK)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 1, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_STORM_BLITZ_STICK)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        float fLumi = (sinf(WorldTime * 0.002f) + 0.5f) * 0.5f;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_GREAT_LORD_SCEPTER)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 1, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE | RENDER_BRIGHT, Alpha, 3, 1.f, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_GRAND_SOUL_SHIELD && !(RenderType & RENDER_DOPPELGANGER))
    {
        b->BeginRender(1.f);

        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(Light[0] * 0.3f, Light[1] * 0.3f, Light[2] * 0.3f, b->BodyLight);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(2, RENDER_COLOR, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        VectorCopy(Light, b->BodyLight);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, 1.f, 2, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      WorldTime * 0.01f, BITMAP_CHROME);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, 1.f, 1, o->BlendMeshLight, (float)(rand() % 10) * 0.1f,
                      (float)(rand() % 10) * 0.1f);

        float Luminosity = sinf(WorldTime * 0.001f) * 0.4f + 0.6f;
        Vector(Light[0] * Luminosity, Light[0] * Luminosity, Light[0] * Luminosity, b->BodyLight);
        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, 1.f, 2, o->BlendMeshLight, WorldTime * 0.0001f,
                      WorldTime * 0.0005f);
        b->EndRender();
        return true;
    }
    return false;
}

bool TryDrawElementalShield(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_ELEMENTAL_SHIELD)
    {
        b->BeginRender(1.f);
        glColor4f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2], 0.8f);
        b->RenderMesh(1, RENDER_TEXTURE, 0.8f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        glColor4f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2], 0.5f);
        b->RenderMesh(3, RENDER_TEXTURE, 0.5f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

        glColor3f(b->BodyLight[0], b->BodyLight[1], b->BodyLight[2]);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, 1.f, 2, o->BlendMeshLight, WorldTime * 0.0005f, o->BlendMeshTexCoordV);
        b->RenderMesh(3, RENDER_TEXTURE, 1.f, 3, o->BlendMeshLight, (float)(rand() % 10) * 0.1f,
                      (float)(rand() % 10) * 0.1f);
        b->EndRender();
        return true;
    }

    if (Type == MODEL_BATTLE_BOW && (RenderType & RENDER_EXTRA))
    {
        RenderType -= RENDER_EXTRA;
        Vector(0.1f, 0.1f, 0.1f, b->BodyLight);
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_ANGEL && b->NumMeshs)
    {
        b->RenderBody(RENDER_TEXTURE, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        if (RenderType & RENDER_CHROME)
        {
            Vector(0.75f, 0.55f, 0.5f, b->BodyLight);
            b->RenderMesh(0, RENDER_CHROME4 | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_CHROME | RENDER_TEXTURE | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
        return true;
    }
    return false;
}

bool TryDrawSiegePotion(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_SIEGE_POTION)
    {
        b->BeginRender(1.f);
        if (o->HiddenMesh == 1)
        {
            glColor3f(1.f, 1.f, 1.f);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(0.1f, 0.5f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_METAL | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RENDER_CHROME | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else if (o->HiddenMesh == 0)
        {
            glColor3f(1.f, 1.f, 1.f);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            Vector(0.1f, 0.5f, 1.f, b->BodyLight);
            b->RenderMesh(1, RENDER_METAL | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        b->EndRender();
        return true;
    }

    if (Type == MODEL_HELPER + 7)
    {
        b->BeginRender(1.f);
        if (o->HiddenMesh == 1)
        {
            glColor3f(1.f, 1.f, 1.f);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else if (o->HiddenMesh == 0)
        {
            glColor3f(1.f, 1.f, 1.f);
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        b->EndRender();
        return true;
    }

    if (Type == MODEL_LIFE_STONE_ITEM)
    {
        b->BeginRender(1.f);
        glColor3f(1.f, 1.f, 1.f);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(0, RENDER_TEXTURE, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(0.f, 0.5f, 1.f, b->BodyLight);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, 1.f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->EndRender();
        return true;
    }
    return false;
}

bool TryDrawBolt(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_BOLT || Type == MODEL_ARROWS)
    {
        if (g_isCharacterBuff(o, eBuff_InfinityArrow))
        {
            Vector(1.f, 0.8f, 0.2f, b->BodyLight);
            b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderBody(RENDER_CHROME | RENDER_BRIGHT, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
        {
            b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        return true;
    }

    if (o->m_bpcroom == TRUE &&
             (Type == MODEL_PLATE_HELM || Type == MODEL_PLATE_ARMOR || Type == MODEL_PLATE_PANTS ||
              Type == MODEL_PLATE_GLOVES || Type == MODEL_PLATE_BOOTS))
    {
        if (Type == MODEL_PLATE_ARMOR)
        {
            vec3_t EndRelative, EndPos;
            Vector(0.f, 0.f, 0.f, EndRelative);

            b->TransformPosition(o->BoneTransform[0], EndRelative, EndPos, true);

            Vector(0.4f, 0.6f, 0.8f, o->Light);
            CreateSprite(BITMAP_LIGHT, EndPos, 6.0f, o->Light, o, 0.5f);

            float Luminosity;
            Luminosity = sinf(WorldTime * 0.05f) * 0.4f + 0.9f;
            Vector(Luminosity * 0.3f, Luminosity * 0.5f, Luminosity * 0.8f, o->Light);
            CreateSprite(BITMAP_LIGHT, EndPos, 2.0f, o->Light, o);
        }

        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(0.9f, 0.7f, 1.0f, b->BodyLight);

        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FENRIR_THUNDER);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_METAL, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FENRIR_THUNDER);
        VectorCopy(Light, b->BodyLight);
        return true;
    }

    if (Type == MODEL_JEWEL_OF_HARMONY || Type == MODEL_LOWER_REFINE_STONE || Type == MODEL_HIGHER_REFINE_STONE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawSeedFire(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type >= MODEL_SEED_FIRE && Type <= MODEL_SEED_EARTH)
    {
        int iCategoryIndex = Type - (MODEL_SEED_FIRE) + 1;
        switch (iCategoryIndex)
        {
            case 1:  // 0~9
                Vector(0.9f, 0.1f, 0.2f, b->BodyLight);
                break;
            case 2:  // 10~15
                Vector(0.4f, 0.5f, 1.0f, b->BodyLight);
                break;
            case 3:  // 16~20
                Vector(1.0f, 1.0f, 1.0f, b->BodyLight);
                break;
            case 4:  // 21~28
                Vector(0.4f, 1.0f, 0.6f, b->BodyLight);
                break;
            case 5:  // 29~33
                Vector(1.0f, 0.8f, 0.4f, b->BodyLight);
                break;
            case 6:  // 34~40
                Vector(1.0f, 0.4f, 1.0f, b->BodyLight);
                break;
        }
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type >= MODEL_SEED_SPHERE_FIRE_1 && Type <= MODEL_SEED_SPHERE_EARTH_5)
    {
        DrawSeedSphereFire1(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (Type == MODEL_HELPER + 71 || Type == MODEL_HELPER + 72 || Type == MODEL_HELPER + 73 ||
             Type == MODEL_HELPER + 74 || Type == MODEL_HELPER + 75)
    {
        int   _angle = int(b->BodyAngle[1]) % 360;
        float _meshLight1;
        if (0 < _angle && _angle <= 180)
        {
            _meshLight1 = 0.2f - (sinf(Q_PI * (_angle) / 180.0f) * 0.2f);
        }
        else
        {
            _meshLight1 = 0.2f;
        }
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, 0.35f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, _meshLight1, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, 2, _meshLight1, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawSkeletonPcbang(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_SKELETON_PCBANG)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        Vector(0.9f, 0.8f, 1.0f, b->BodyLight);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FENRIR_THUNDER);
        b->RenderBody(RENDER_BRIGHT | RENDER_METAL, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FENRIR_THUNDER);
        VectorCopy(Light, b->BodyLight);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_CURSEDTEMPLE_ALLIED_PLAYER)
    {
        DrawCursedtempleAlliedPlayer(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_CURSEDTEMPLE_ILLUSION_PLAYER)
    {
        DrawCursedtempleIllusionPlayer(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_HALLOWEEN)
    {
        DrawHalloween(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_PANDA)
    {
        vec3_t Light;
        vec3_t vPos;

        VectorCopy(o->Position, vPos);
        Vector(1.f, 0.6f, 0.2f, Light);
        if (rand_fps_check(100))
        {
            CreateEffect(MODEL_ARROWSRE06, vPos, o->Angle, Light, 2, o, 0, 0, 0, 0, 1.f);
            CreateEffect(MODEL_ARROWSRE06, vPos, o->Angle, Light, 2, o, 1, 0, 0, 0, 1.f);
        }

        float fLumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_PANDABODY_R);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);

        int        iAnimationFrame      = (int)o->AnimationFrame;
        static int iPriorAnimationFrame = 0;
        iPriorAnimationFrame            = iAnimationFrame;
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_XMAS_EVENT_CHANGE_GIRL)
    {
        DrawXmasEventChangeGirl(b, o, Type, Alpha, RenderType);
        return true;
    }
    return false;
}

bool TryDrawXmasEventChaDeer(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->SubType == MODEL_XMAS_EVENT_CHA_DEER)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float fLumi = (sinf(WorldTime * 0.002f) + 1.f) * 0.5f;
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_BLOOD + 1);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_BLOOD + 1);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, 1, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_BLOOD + 1);
        return true;
    }

    if (o->Kind == KIND_PLAYER && o->Type == MODEL_PLAYER && o->SubType == MODEL_GM_CHARACTER)
    {
        DrawGmCharacter(b, o, Type, Alpha, RenderType);
        return true;
    }

    if (Type == MODEL_HELPER + 69)
    {
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float Luminosity = (sinf(WorldTime * 0.003f) + 1) * 0.3f + 0.3f;
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, Luminosity, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_HELPER + 70)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_HELPER + 81)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_HELPER + 82)
    {
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }
    return false;
}

bool TryDrawHelper66(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_HELPER + 66)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME4, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);

        float Luminosity = (sinf(WorldTime * 0.003f) + 1) * 0.3f + 0.6f;
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, Luminosity, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_POTION + 100)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type >= static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_BEGIN &&
             o->Type <= static_cast<int>(MODEL_TYPE_CHARM_MIXWING) + EWS_END)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_HELPER + 107)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_HELPER + 104)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, 0.2f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_HELPER + 105)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, 0.2f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type >= MODEL_HELPER + 109 &&
             o->Type <= MODEL_HELPER + 112)  // Cash-shop rings
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool TryDrawHelper113(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Type >= MODEL_HELPER + 113 &&
             o->Type <= MODEL_HELPER + 115)  // Cash-shop pendants
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type >= MODEL_POTION + 112 && o->Type <= MODEL_POTION + 113)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_POTION + 120)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_POTION + 121 || o->Type == MODEL_POTION + 122)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_POTION + 123 || o->Type == MODEL_POTION + 124)
    {
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (o->Type == MODEL_WING + 130)
    {
        if (b->BodyLight[0] == 1 && b->BodyLight[1] == 1 && b->BodyLight[2] == 1)
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            glColor3fv(b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        return true;
    }

    if (o->Type == MODEL_POTION + 134)
    {
        //b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight, o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_PACKAGEBOX_RED);
        return true;
    }
    return false;
}

bool TryDrawPotion135(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Type == MODEL_POTION + 135)
    {
        //b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight, o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_PACKAGEBOX_BLUE);
        return true;
    }

    if (o->Type == MODEL_POTION + 136)
    {
        //b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight, o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_PACKAGEBOX_GOLD);
        return true;
    }

    if (o->Type == MODEL_POTION + 137)
    {
        //b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight, o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_PACKAGEBOX_GREEN);
        return true;
    }

    if (o->Type == MODEL_POTION + 138)
    {
        //b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight, o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_PACKAGEBOX_PUPLE);
        return true;
    }

    if (o->Type == MODEL_POTION + 139)
    {
        //b->RenderBody(RENDER_TEXTURE,o->Alpha,o->BlendMesh,o->BlendMeshLight, o->BlendMeshTexCoordU,o->BlendMeshTexCoordV,o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_PACKAGEBOX_SKY);
        return true;
    }

    if (o->Type >= MODEL_POTION + 114 && o->Type <= MODEL_POTION + 119)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_INGAMESHOP_PRIMIUM6);
        return true;
    }

    if (o->Type >= MODEL_POTION + 126 && o->Type <= MODEL_POTION + 129)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_INGAMESHOP_COMMUTERTICKET4);
        return true;
    }

    if (o->Type >= MODEL_POTION + 130 && o->Type <= MODEL_POTION + 132)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, -1, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      BITMAP_INGAMESHOP_SIZECOMMUTERTICKET3);
        return true;
    }
    return false;
}

bool TryDrawHelper121(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (o->Type == MODEL_HELPER + 121)
    {
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.2f) * 0.3f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_FREETICKET_R);
        return true;
    }

    if (Type >= MODEL_POTION + 141 && Type <= MODEL_POTION + 144)
    {
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_SKELETON_TRANSFORMATION_RING)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderBody(RENDER_BRIGHT | RENDER_CHROME, 0.5f, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (o->Type == MODEL_15GRADE_ARMOR_OBJ_ARMLEFT || o->Type == MODEL_15GRADE_ARMOR_OBJ_ARMRIGHT ||
             o->Type == MODEL_15GRADE_ARMOR_OBJ_BODYLEFT || o->Type == MODEL_15GRADE_ARMOR_OBJ_BODYRIGHT ||
             o->Type == MODEL_15GRADE_ARMOR_OBJ_BOOTLEFT || o->Type == MODEL_15GRADE_ARMOR_OBJ_BOOTRIGHT ||
             o->Type == MODEL_15GRADE_ARMOR_OBJ_HEAD || o->Type == MODEL_15GRADE_ARMOR_OBJ_PANTLEFT ||
             o->Type == MODEL_15GRADE_ARMOR_OBJ_PANTRIGHT)
    {
        float fLight, texCoordU;

        fLight = 0.8f - absf(sinf(WorldTime * 0.0018f) * 0.5f);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLight - 0.1f, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        texCoordU = absf(sinf(WorldTime * 0.0005f));
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLight - 0.3f, texCoordU, o->BlendMeshTexCoordV,
                      BITMAP_RGB_MIX);
        b->RenderMesh(0, RENDER_TEXTURE | RENDER_CHROME4, o->Alpha, 0, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM

    if (Type == MODEL_HELPER + 128 || Type == MODEL_HELPER + 129)
    {
        float fEyeBlinkingTime = sinf(WorldTime * 0.005f) + 1;

        b->RenderBody(RENDER_TEXTURE, 1.0f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        b->RenderMesh(0, RENDER_BRIGHT | RENDER_CHROME, 0.3f, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, fEyeBlinkingTime, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }

#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM
#ifdef LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2

    if (Type >= MODEL_HELPER + 130 && Type <= MODEL_HELPER + 133)
    {
        DrawHelper130(b, o, Type, Alpha, RenderType);
        return true;
    }

#endif  //LJH_ADD_ITEMS_EQUIPPED_FROM_INVENTORY_SYSTEM_PART_2
    return false;
}

bool TryDrawPhoenixSoulStar(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (g_CMonkSystem.EqualItemModelType(Type) == MODEL_PHOENIX_SOUL_STAR)  //ok
    {
        float fLumi = (sinf(WorldTime * 0.003) + 1.f) * 0.3f + 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_BRIGHT, o->Alpha * fLumi, 0, o->BlendMeshLight * fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_PHOENIXSOULWING);

        Vector(.15f, 1.f, .25f, b->BodyLight);
        glColor3fv(b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(1, RENDER_BRIGHT | RENDER_CHROME3, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        return true;
    }

    if (Type == MODEL_SWORD_35_WING)
    {
        float fLumi = (sinf(WorldTime * 0.003) + 1.f) * 0.3f + 0.4f;
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(0, RENDER_BRIGHT, o->Alpha * fLumi, 0, o->BlendMeshLight * fLumi, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, BITMAP_PHOENIXSOULWING);

        Vector(.15f, 1.f, .25f, b->BodyLight);
        glColor3fv(b->BodyLight);
        b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(1, RENDER_CHROME3 | RENDER_BRIGHT, o->Alpha, 1, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        return true;
    }

    if (Type == MODEL_PHOENIX_SOUL_HELMET)
    {
        float fLumi = (sinf(WorldTime * 0.003) + 1.f) * 0.3f + 0.4f;
        if (b->HideSkin == true)
        {
            glColor3fv(b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, -1);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, -1);
            b->RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, o->Alpha * fLumi, 2, o->BlendMeshLight * fLumi,
                          (double)(-int(WorldTime) % 1000) * 0.00009f, o->BlendMeshTexCoordV, -1);
        }
        else
        {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, o->Alpha * fLumi, 2, o->BlendMeshLight * fLumi,
                          (double)(-int(WorldTime) % 1000) * 0.00009f, o->BlendMeshTexCoordV, -1);
        }
        return true;
    }
    return false;
}

bool TryDrawPhoenixSoulArmor(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_PHOENIX_SOUL_ARMOR)
    {
        float fLumi = (sinf(WorldTime * 0.003) + 1.f) * 0.3f + 0.4f;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      (double)(-int(WorldTime) % 1000) * 0.00009f, -1);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, o->Alpha * fLumi, 1, o->BlendMeshLight * fLumi,
                      (double)(-int(WorldTime) % 1000) * 0.00009f, o->BlendMeshTexCoordV, -1);
        b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        return true;
    }

    if (Type == MODEL_ARMORINVEN_74)
    {
        vec3_t Light;
        VectorCopy(b->BodyLight, Light);
        glColor3fv(b->BodyLight);
        float fLumi = (sinf(WorldTime * 0.003) + 1.f) * 0.3f + 0.4f;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      (double)(-int(WorldTime) % 1000) * 0.00009f, o->BlendMeshTexCoordV, -1);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, o->Alpha * fLumi, o->BlendMesh, o->BlendMeshLight * fLumi,
                      (double)(-int(WorldTime) % 1000) * 0.00009f, o->BlendMeshTexCoordV, -1);
        VectorCopy(Light, b->BodyLight);
        return true;
    }

    if (Type == MODEL_PHOENIX_SOUL_BOOTS)
    {
        glColor3fv(b->BodyLight);
        float fLumi = (sinf(WorldTime * 0.003) + 1.f) * 0.3f + 0.4f;
        b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, -1);
        b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                      (double)(-int(WorldTime) % 1000) * 0.00009f, o->BlendMeshTexCoordV, -1);
        b->RenderMesh(1, RENDER_CHROME | RENDER_BRIGHT, o->Alpha * fLumi, 1, o->BlendMeshLight * fLumi,
                      (double)(-int(WorldTime) % 1000) * 0.00009f, o->BlendMeshTexCoordV, -1);
        return true;
    }

    if (Type == MODEL_CAPE_OF_FIGHTER || Type == MODEL_WING + 135)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }

    if (Type == MODEL_CAPE_OF_OVERRULE)
    {
        if (b->BodyLight[0] == 1 && b->BodyLight[1] == 1 && b->BodyLight[2] == 1)
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            glColor3fv(b->BodyLight);
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
        else
        {
            Vector(1.f, 1.f, 1.f, b->BodyLight);
            glColor3fv(b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        return true;
    }
    return false;
}

bool TryDrawSacredHelm(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (Type == MODEL_SACRED_HELM || Type == MODEL_STORM_HARD_HELM)
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type == MODEL_PIERCING_HELM)
    {
        if (b->HideSkin)
        {
            ::glColor3fv(b->BodyLight);
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        else
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if ((g_CMonkSystem.EqualItemModelType(Type) == MODEL_SACRED_GLOVE) ||
             (g_CMonkSystem.EqualItemModelType(Type) == MODEL_STORM_HARD_GLOVE) ||
             (g_CMonkSystem.EqualItemModelType(Type) == MODEL_PIERCING_BLADE_GLOVE) ||
             (g_CMonkSystem.EqualItemModelType(Type) == MODEL_PHOENIX_SOUL_STAR))
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        return true;
    }

    if (Type >= MODEL_CHAIN_DRIVE_PARCHMENT && Type <= MODEL_INCREASE_BLOCK_PARCHMENT)
    {
        b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV, o->HiddenMesh);
        float fLumi = (sinf(WorldTime * 0.0015f) + 1.0f) * 0.5f;
        b->RenderBody(RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 0, fLumi, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh, BITMAP_ROOLOFPAPER_EFFECT_R);
        return true;
    }

    if (Check_LuckyItem(Type, -MODEL_ITEM))
    {
        DrawItem(b, o, Type, Alpha, RenderType);
        return true;
    }
    return false;
}
} // namespace

void RenderPartObjectBody(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType)
{
    if (TryDrawClassicArmorAndEarlyWings(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawWingsAndArchangelWeapons(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawCrossbowsAndRunicWeapons(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawSceptersAndWeapons(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawImperialWeaponsAndShields(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawCastleQuestItems(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawCondorUpgradeItems(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawGuardianShiled(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawPotion64(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawEyeOfAbyssal(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawPotion61(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawPotion70(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawPotion145(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawHelper126(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawPotion94(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawPotion96(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawDarkReignBlade(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawExplosionBlade(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawAlbatrossBow(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawMisteryHelm(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawCharacterServiceCards(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawFaithArmorAndHelms(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawFaithWeaponsAndQuestMap(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawSiegeWeapons(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawGuardianAndSiegeConsumables(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawElementalShield(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawSiegePotion(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawBolt(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawSeedFire(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawSkeletonPcbang(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawXmasEventChaDeer(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawHelper66(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawHelper113(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawPotion135(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawHelper121(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawPhoenixSoulStar(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawPhoenixSoulArmor(b, o, Type, Alpha, RenderType))
        return;
    if (TryDrawSacredHelm(b, o, Type, Alpha, RenderType))
        return;
    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
}

namespace
{
bool DrawPrimaryTintSpecialWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_LEGENDARY_STAFF)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_KNIGHT_BLADE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_DARK_REIGN_BLADE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0, Texture);
        return true;
    }
    if (Type == MODEL_RUNE_BLADE || Type == MODEL_DRAGON_SPEAR || Type == MODEL_ELEMENTAL_MACE ||
             Type == MODEL_ELEMENTAL_SHIELD)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh, Texture);
        return true;
    }
    if (Type >= MODEL_BATTLE_SCEPTER && Type <= MODEL_DIVINE_SCEPTER_OF_ARCHANGEL)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      o->HiddenMesh, Texture);
        return true;
    }
    if (Type == MODEL_FLAMBERGE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      5);
        return true;
    }
    if (Type == MODEL_SWORD_BREAKER)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_IMPERIAL_SWORD)
    {
        b->RenderMesh(2, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_DEADLY_STAFF)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      -1, Texture);
        o->BlendMesh = 1;
        Vector(1.f, 1.f, 1.f, b->BodyLight);
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_STAFF + 32)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool DrawPrimaryTintShieldsAndClassicHelms(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_FROST_BARRIER)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_GUARDIAN_SHILED)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_SERAPHIM_HELM)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_FAITH_HELM)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_HELM + 53)
    {
        b->RenderMesh(2, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_CROSS_SHIELD)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_BEUROBA)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool DrawPrimaryTintWandsAndMonkEquipment(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_CHROMATIC_STAFF)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_RAVEN_STICK)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_STRYKER_SCEPTER)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_AIR_LYN_BOW)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type >= MODEL_SACRED_GLOVE && Type <= MODEL_PHOENIX_SOUL_STAR)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_SACRED_HELM || Type == MODEL_STORM_HARD_HELM)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PIERCING_HELM)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool DrawPrimaryTintMonkArmor(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_SACRED_ARMOR)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_STORM_HARD_ARMOR)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PIERCING_ARMOR)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_HELMET)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_ARMOR)
    {
        b->RenderMesh(2, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_ARMORINVEN_74)
    {
        if (RenderType & RENDER_METAL)
        {
            b->RenderMesh(0, RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(0, RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
        b->RenderMesh(0, RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_BOOTS)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

void DrawPrimaryTintGeometry(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (DrawPrimaryTintSpecialWeapons(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawPrimaryTintShieldsAndClassicHelms(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawPrimaryTintWandsAndMonkEquipment(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawPrimaryTintMonkArmor(b, o, Type, Alpha, RenderType, Texture))
        return;

    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  -1, Texture);
}
} // namespace

void RenderPartObjectBodyColor(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, float Bright, int Texture,
                               int iMonsterIndex)
{
    if (Type >= MODEL_HELM_MONK && Type <= MODEL_BOOTS_MONK + MODEL_ITEM_COMMONCNT_RAGEFIGHTER)
        Type = g_CMonkSystem.OrginalTypeCommonItemMonk(Type);
    if ((RenderType & RENDER_LIGHTMAP) == RENDER_LIGHTMAP)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
    }
    else if (Type == MODEL_DRAKAN)
    {
        if (RenderType & RENDER_EXTRA)
        {
            RenderType -= RENDER_EXTRA;
            Vector(1.f, 0.1f, 0.1f, b->BodyLight);
        }
        else
        {
            Vector(0.2f, 0.2f, 0.8f, b->BodyLight);
            //Vector(1.0f,0.5f,0.0f,b->BodyLight);
        }
    }
    else if (iMonsterIndex >= 493 && iMonsterIndex <= 502)
    {
        if (iMonsterIndex == 495)
        {
            Vector(1.0f, 0.8f, 0.0f, b->BodyLight);
        }
        else if (iMonsterIndex == 496)
        {
            Vector(1.0f, 0.6f, 0.0f, b->BodyLight);
        }
        else if (iMonsterIndex == 499)
        {
            Vector(1.0f, 0.5f, 0.0f, b->BodyLight);
        }
        else if (iMonsterIndex == 501)
        {
            Vector(1.0f, 0.5f, 0.0f, b->BodyLight);
        }
        else
        {
            Vector(1.f, 0.6f, 0.1f, b->BodyLight);
        }
    }
    else
    {
        PartObjectColor(Type, Alpha, Bright, b->BodyLight, (RenderType & RENDER_EXTRA) ? true : false);
    }

    if (Type == MODEL_ELEMENTAL_MACE)
    {
        o->HiddenMesh = 2;
    }

    DrawPrimaryTintGeometry(b, o, Type, Alpha, RenderType, Texture);

    if (Type == MODEL_ELEMENTAL_MACE)
    {
        o->HiddenMesh = -1;
    }
}


namespace
{
bool DrawSecondaryTintSpecialWeapons(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_LEGENDARY_STAFF)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_KNIGHT_BLADE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_DARK_REIGN_BLADE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0, Texture);
        return true;
    }
    if (Type == MODEL_GRAND_SOUL_SHIELD || Type == MODEL_ELEMENTAL_SHIELD)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      -1, Texture);
        return true;
    }
    if (Type == MODEL_ILLUSION_SORCERER_COVENANT)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      1, Texture);
        return true;
    }
    if (Type == MODEL_POTION + 64)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      0, Texture);
        return true;
    }
    if (Type == MODEL_FLAMBERGE)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                      5, Texture);
        return true;
    }
    return false;
}

bool DrawSecondaryTintShieldsAndClassicHelms(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_FROST_BARRIER)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_SERAPHIM_HELM)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_FAITH_HELM)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_HELM + 53)
    {
        b->RenderMesh(2, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type >= MODEL_SACRED_GLOVE && Type <= MODEL_PHOENIX_SOUL_STAR)
    {
        b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_SACRED_HELM || Type == MODEL_STORM_HARD_HELM)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PIERCING_HELM)
    {
        ::glColor3fv(b->BodyLight);
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

bool DrawSecondaryTintWandsAndMonkEquipment(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (Type == MODEL_SACRED_ARMOR)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_STORM_HARD_ARMOR)
    {
        b->RenderMesh(1, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PIERCING_ARMOR)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_HELMET)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_ARMOR)
    {
        b->RenderMesh(2, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_ARMORINVEN_74)
    {
        b->RenderMesh(0, RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    if (Type == MODEL_PHOENIX_SOUL_BOOTS)
    {
        b->RenderMesh(0, RenderType, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                      o->BlendMeshTexCoordV);
        return true;
    }
    return false;
}

void DrawSecondaryTintGeometry(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, int Texture)
{
    if (DrawSecondaryTintSpecialWeapons(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawSecondaryTintShieldsAndClassicHelms(b, o, Type, Alpha, RenderType, Texture))
        return;
    if (DrawSecondaryTintWandsAndMonkEquipment(b, o, Type, Alpha, RenderType, Texture))
        return;

    b->RenderBody(RenderType, Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV,
                  -1, Texture);
}
} // namespace

void RenderPartObjectBodyColor2(BMD* b, OBJECT* o, int Type, float Alpha, int RenderType, float Bright, int Texture)
{
    if (Type >= MODEL_HELM_MONK && Type <= MODEL_BOOTS_MONK + MODEL_ITEM_COMMONCNT_RAGEFIGHTER)
        Type = g_CMonkSystem.OrginalTypeCommonItemMonk(Type);

    if ((RenderType & RENDER_LIGHTMAP) == RENDER_LIGHTMAP)
    {
        Vector(1.f, 1.f, 1.f, b->BodyLight);
    }
    else if ((RenderType & RENDER_CHROME3) == RENDER_CHROME3)
    {
        PartObjectColor3(Type, Alpha, Bright, b->BodyLight, (RenderType & RENDER_EXTRA) ? true : false);
    }
    else
    {
        PartObjectColor2(Type, Alpha, Bright, b->BodyLight, (RenderType & RENDER_EXTRA) ? true : false);
    }
    DrawSecondaryTintGeometry(b, o, Type, Alpha, RenderType, Texture);
}
