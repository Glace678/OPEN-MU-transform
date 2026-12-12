"""Exact trusted client routes for fixed atlases that do not come from BMD UVs.

These bindings are source-code contracts, not arbitrary art-plan declarations.
No dynamic family or directory glob qualifies. Verify new consumers before
widening this table. Existing UV, appearance and genuine-detail gates still run.
"""
from dataclasses import dataclass

import retouch
import textures

CLIENT = "MuMain/src/source/"


@dataclass(frozen=True)
class FixedRoute:
    identifier: str
    channels: str
    additive: bool
    load_proof: tuple[str, ...]
    draw_proof: tuple[str, ...]


MINIMAP = FixedRoute(
    "world-minimap-full-clamp",
    "RGBA",
    False,
    (
        CLIENT + "World/MapInfra/MapManager.cpp:1198,1227-1248,1529-1532 CMapManager::LoadWorld",
        CLIENT + "UI/NewUI/HUD/NewUIMiniMap.cpp:227-244 CNewUIMiniMap::LoadImages",
        CLIENT + "Render/Textures/ZzzTexture.h:14-20 default GL_CLAMP_TO_EDGE",
    ),
    (
        CLIENT + "UI/NewUI/HUD/NewUIMiniMap.cpp:137-162 CNewUIMiniMap::Render straight alpha/alpha-test",
        CLIENT + "Render/Textures/ZzzOpenglUtil.cpp:1610-1644 RenderBitRotate [0,1] UVs",
        CLIENT + "Render/Sprites/GlobalBitmap.cpp:133-148,881-907 proportionally padded logical layout",
    ),
)

KANTURU = FixedRoute(
    "kanturu-second-effect-full-clamp-additive",
    "RGB",
    True,
    (
        CLIENT + "World/MapInfra/MapManager.cpp:431 CMapManager::Load GL_CLAMP_TO_EDGE",
        CLIENT + "Engine/Object/ZzzOpenData.cpp:5551 BITMAP_KANTURU_2ND_EFFECT1",
    ),
    (
        CLIENT + "World/GameMaps/GM_Kanturu_2nd.cpp:336-337 subtype-0 CreateSprite calls",
        CLIENT + "Engine/Object/ZzzCharacter.cpp:13628,13634 same slot",
        CLIENT + "Render/Effects/zzzeffectsprite.cpp:146-188 RenderSprites default subtype enables additive",
        CLIENT + "Render/Effects/BillboardStream.h:19-24 Emit / BillboardBasis.h:20-35 [0,1] UVs",
        CLIENT + "Render/Textures/ZzzOpenglUtil.cpp:469-477 EnableAlphaBlend GL_ONE,GL_ONE",
    ),
)

ROUTES = {
    "world1/mini_map.ozt": MINIMAP,
    "world2/mini_map.ozt": MINIMAP,
    "object39/k_effect_01.ozj": KANTURU,
}


def exact_route(path, record=None):
    route = ROUTES.get(path.casefold())
    # The sprite proof is not authority for any new model use of the same
    # file. Require review before applying either rectangle/format policy.
    if route and record is not None and (record.users or record.faces or record.uncertain):
        return None
    return route


def material_flags(route, item):
    if "additive" in item and item["additive"] is not route.additive:
        raise ValueError("art plan cannot override the audited blend mode")
    if "tileable" in item and item["tileable"] is not False:
        raise ValueError("art plan cannot override the audited clamp mode")
    return route.additive, False


def validate_layout(route, source, physical, pot):
    if source.mode != route.channels:
        raise textures.TextureError("image channels disagree with audited native rectangle")
    width, height = source.size
    scale = physical[0] // width
    if tuple(n * scale for n in source.size) != physical or tuple(n * scale for n in pot(source.size)) != pot(physical):
        raise textures.TextureError("audited rectangle would alter logical UV padding")


def verify_current_jpeg(payload, size, black):
    """Also verify actual HD ACCURATEDCT; legacy encoder already gates Pillow+FASTDCT."""
    if black is None or not black.any():
        raise textures.TextureError("audited additive asset requires a source black mask")
    if int(retouch.native_read_jpeg(payload, size, hd=True)[black].max()) != 0:
        raise textures.TextureError("client ACCURATEDCT polluted the source-defined black background")
