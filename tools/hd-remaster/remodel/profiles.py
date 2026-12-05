"""Authoring profiles. UV landmarks use source BMD (top-left) coordinates.
The eye row, nose, lips, profile and ear bands are *inside* actual atlas islands.
No decorations are created on an empty surface.
"""
import math
from pathlib import Path

# center between eyes, eyes row, half cheek width, eye->mouth distance.
FACE_UV = {
    "skin_wizard_01": (.750,.098,.075,.060), "skin_barbarian_01": (.750,.098,.066,.065),
    "skin_special_01": (.750,.098,.067,.065), "level_man02": (.747,.098,.064,.065),
    "skin_warrior_01": (.753,.104,.058,.061), "smith": (.748,.102,.069,.063),
    "magic_shop01b": (.176,.135,.071,.063),
    "skinclass301": (.75,.10,.068,.060), "skinclass302": (.75,.10,.068,.060),
    "skinclass303": (.75,.099,.071,.062),
}
HAIR_WORDS=("hair","fur","feather","mane")
METAL_WORDS=("helm","armor","armour","shield","sword","axe","mace","staff","spear","crossbow","hammer","blade")
CLOTH_WORDS=("robe","cloak","cape","cloth","skirt","mantle","pant","wing","dress","flag")
LEATHER_WORDS=("boot","glove","belt","leather","bracer")
SKIN_WORDS=("face","head","skin","body","bip","arm","thigh","calf","hand","foot","finger","spine","neck")

def role(model, texture, bone=""):
    path=Path(model); stem=path.stem.lower(); t=Path(texture).stem.lower(); b=bone.lower()
    if any(x in t for x in HAIR_WORDS): return "hair"
    if stem.startswith(("axe","sword","spear","mace","bow","crossbow","staff","wand","shield")): return "edge"
    if t in FACE_UV and ("head" in b or "helmclass" in stem): return "face"
    if ("head" in b or "face" in t) and not stem.startswith(("helmmale","helmmonk","helmelf")): return "face"
    if any(x in t for x in CLOTH_WORDS): return "cloth"
    if any(x in t for x in LEATHER_WORDS): return "leather"
    if any(x in t for x in METAL_WORDS) or (stem.startswith(("helm","armor")) and "class" not in stem): return "plate"
    if ("class" in stem or path.parts[0].lower() in ("npc","monster")) and any(x in b for x in SKIN_WORDS):
        if "finger" in b or "hand" in b:return "knuckle"
        if "upperarm" in b or "clavicle" in b:return "deltoid"
        if "forearm" in b:return "forearm"
        if "calf" in b or "thigh" in b:return "leg"
        if "spine" in b:return "torso"
        return "anatomy"
    if any(x in stem for x in CLOTH_WORDS): return "cloth"
    if any(x in stem for x in LEATHER_WORDS): return "leather"
    return "surface"

def g(x,y,s,t):
    q=(x/s)**2+(y/t)**2
    return math.exp(-q) if q < 15 else 0.

def face_height(x,y):
    if abs(x)>1.6 or y<-.9 or y>2: return 0.
    a=abs(x)
    nose=.86*g(x,y-.42,.17,.53)+.85*g(x,y-.61,.25,.18)+.33*g(a-.19,y-.64,.13,.10)
    eyes=-.72*g(a-.49,y,.23,.16)+.55*g(a-.51,y+.19,.36,.13)
    lids=.19*g(a-.48,y-.10,.27,.08)
    cheeks=.43*g(a-.67,y-.54,.38,.37)
    lips=.32*g(x,y-.95,.39,.074)+.27*g(x,y-1.12,.34,.085)-.25*g(x,y-1.026,.40,.052)
    return nose+eyes+lids+cheeks+lips+.36*g(x,y-1.48,.55,.22)+.28*g(a-1.13,y-.24,.13,.43)

def landmarks(texture):
    cfg=FACE_UV.get(Path(texture).stem.lower())
    if not cfg: return []
    cx,cy,rx,dy=cfg
    # Actual loops around both sockets, nasal bridge/ala, vermilion and ear rims.
    sites=[(0,-.23),(0,.20),(0,.45),(0,.64),(-.19,.65),(.19,.65),(0,1.44)]
    for sign in (-1,1):
        sites.extend((sign*(.48+.23*math.cos(k*math.pi/4)),.14*math.sin(k*math.pi/4)) for k in range(8))
        sites.extend((sign*(1.10+.09*math.cos(k*math.pi/4)),.21+.35*math.sin(k*math.pi/4)) for k in range(8))
    sites.extend((x,y) for x in (-.30,-.14,0,.14,.30) for y in (.95,1.07))
    return [(cx+x*rx,cy+y*dy) for x,y in sites]

def shape(kind, tex, uv, xyz, front, tone, fine, bary_min):
    # x/y/z are signed bone-region envelope coordinates. All amplitudes below
    # are relative; caller caps displacement again against parent triangle altitude.
    x,y,z=xyz; u,v=uv
    if kind=="face":
        cfg=FACE_UV.get(Path(tex).stem.lower())
        if cfg:
            cx,cy,rx,dy=cfg
            fx,fy=(u-cx)/rx,(v-cy)/dy
            if abs(fx)<1.6 and -.9<fy<2:
                return .042*face_height(fx,fy)
            # Hair painted onto an opaque scalp, source-guided layered locks.
            if v<cy and front>.05: return .009*(.35+.65*math.sin((u*12+v*3)*math.tau))*(1-tone)
        return .021*front*face_height(x*1.3,(.3-z)*1.6)+.004*fine
    if kind=="hair": return .018*(.55+.45*math.sin((u*8+2*v+1.6*math.sin(v*4))*math.tau))*(.5+.5*tone)
    if kind=="knuckle":return .018*(.42+.58*math.cos(x*math.pi*2.7))*g(x,z-.12,.90,.48)+.002*fine
    if kind=="deltoid":return .032*(g(x+.18,z-.30,.72,.51)+.62*g(x-.34,z+.31,.50,.49)-.24*g(x,z,.18,.42))
    if kind=="forearm":return .023*(g(x+.23,z-.20,.51,.66)+.42*g(x-.36,z+.24,.31,.61))
    if kind=="leg":return .027*(g(x+.19,z-.33,.66,.38)+.57*g(x-.27,z+.24,.43,.63)-.17*g(x,z,.14,.65))
    if kind=="torso":return .019*(.81*g(abs(x)-.44,z-.40,.43,.35)+.34*g(abs(x)-.24,z+.25,.25,.52)-.19*g(x,z,.10,.63))
    if kind=="anatomy":
        return .017*(g(x-.30,z-.30,.56,.48)+.65*g(x+.35,z+.24,.61,.55)-.30*g(x,z,.20,.68))+.003*fine
    if kind=="edge": return .013*(1-math.exp(-max(0,bary_min)*22))*(.35+.65*abs(fine))+.005*fine
    if kind=="plate": return .012*(.7*math.tanh(fine*2.0)+.3*math.sin(math.pi*min(1,bary_min*4)))
    if kind=="cloth": return .008*(math.sin((u*4+.22*math.sin(v*8))*math.tau)*(.25+.75*abs(fine))+.65*fine)
    if kind=="leather": return .008*(.7*fine+.3*math.sin((v*7+.16*math.sin(u*6))*math.tau))
    return .006*(.8*fine+.2*(tone-.5))
