// Purpose: First Empire Guardian monster mesh pass.
// Entry points: the declarations of the corresponding map module.
// Collaborators: Empire Guardian map handlers and the active encounter.
// Invariant: map behavior stays scoped to its owning world.

#include "stdafx.h"
#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/AI/ZzzAI.h"
#include "Render/Effects/ZzzEffect.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "Audio/DSPlaySound.h"
#include "Engine/Object/ZzzOpenData.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "Render/Models/BoneManager.h"
#include "Engine/Physics/PhysicsManager.h"
#include "World/MapInfra/MapManager.h"
#include "Engine/AI/GOBoid.h"

bool GMEmpireGuardian1::RenderMonster(OBJECT* o, BMD* b, bool ExtraMon)
{
    switch (o->Type)
    {
        case MODEL_RAYMOND: {
            float fBlendMeshLight = (sinf(WorldTime * 0.003f) + 1.0f) * 0.5f;
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
            vec3_t _temp;
            VectorCopy(b->BodyLight, _temp);
            Vector(b->BodyLight[0] * 3.0f, b->BodyLight[0] * 3.0f, b->BodyLight[0] * 3.0f, b->BodyLight);
            b->RenderMesh(1, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, 1, fBlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, BITMAP_RAYMOND_SWORD);
            VectorCopy(_temp, b->BodyLight);
            b->RenderMesh(3, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
            return true;
        case MODEL_LUCAS: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(3, RENDER_BRIGHT | RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);

            b->RenderMesh(4, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            //b->RenderMesh ( 4, RENDER_BRIGHT|RENDER_CHROME, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV );
            //b->RenderMesh ( 4, RENDER_BRIGHT|RENDER_CHROME6, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU, o->BlendMeshTexCoordV );
        }
            return true;
        case MODEL_DEVIL_LORD: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(3, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);

            b->RenderMesh(2, RENDER_TEXTURE | RENDER_BRIGHT, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE | RENDER_CHROME4, o->Alpha, o->BlendMesh, o->BlendMeshLight,
                          o->BlendMeshTexCoordU, o->BlendMeshTexCoordV);
        }
            return true;
        case MODEL_QUARTER_MASTER: {
            b->RenderMesh(0, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(1, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
            b->RenderMesh(2, RENDER_CHROME | RENDER_BRIGHT, 0.3f, 2, 0.3f, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV);
        }
            return true;
        case MODEL_DEFENDER: {
            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
            return true;
        case MODEL_EVIL_GATE: {
            int tileX = int(o->Position[0] / 100);
            int tileY = int(o->Position[1] / 100);

            switch (gMapManager.WorldActive)
            {
                case WD_69EMPIREGUARDIAN1: {
                    if (tileX == 233 && tileY == 55)
                    {
                        o->Position[0] = 23350;
                        o->Position[1] = 5520;
                    }
                    else if ((165 <= tileX && tileX <= 167) && (25 <= tileY && tileY <= 27))
                    {
                        o->Position[0] = 16710;
                        o->Position[1] = 2620;
                    }
                }
                break;
                case WD_70EMPIREGUARDIAN2: {
                    if ((49 <= tileX && tileX <= 51) && (64 <= tileY && tileY <= 66))
                    {
                        o->Position[0] = 5075;
                        o->Position[1] = 6490;
                    }
                    else if ((40 <= tileX && tileX <= 42) && (116 <= tileY && tileY <= 118))
                    {
                        o->Position[0] = 4200;
                        o->Position[1] = 11680;
                    }
                }
                break;
                case WD_71EMPIREGUARDIAN3: {
                    if ((118 <= tileX && tileX <= 120) && (191 <= tileY && tileY <= 193))
                    {
                        o->Scale       = 0.9f;
                        o->Position[0] = 11985;
                        o->Position[1] = 19250;
                    }
                    else if ((221 <= tileX && tileX <= 223) && (159 <= tileY && tileY <= 161))
                    {
                        o->Scale       = 1.08f;
                        o->Position[0] = 22300;
                        o->Position[1] = 16000;
                    }
                }
                break;
            }

            b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                          o->BlendMeshTexCoordV, o->HiddenMesh);
        }
            return true;

        case MODEL_LION_GATE: {
            int tileX = int(o->Position[0] / 100);
            int tileY = int(o->Position[1] / 100);
            switch (gMapManager.WorldActive)
            {
                case WD_69EMPIREGUARDIAN1: {
                    if (tileX == 234 && tileY == 28)
                    {
                        o->Position[0] = 23450;
                        o->Position[1] = 2820;
                    }
                    else if (tileX == 216 && tileY == 80)
                    {
                        o->Position[0] = 21650;
                        o->Position[1] = 8000;
                    }
                    else if (tileX == 194 && tileY == 25)
                    {
                        o->Position[0] = 19450;
                        o->Position[1] = 2530;
                    }
                    else if ((153 <= tileX && tileX <= 155) && (52 <= tileY && tileY <= 54))
                    {
                        o->Scale       = 1.15f;
                        o->Position[0] = 15510;
                        o->Position[1] = 5360;
                    }
                    else if (tileX == 180 && tileY == 79)
                    {
                        o->Position[0] = 18070;
                        o->Position[1] = 7950;
                    }
                }
                break;
                case WD_70EMPIREGUARDIAN2: {
                    if ((74 <= tileX && tileX <= 76) && (66 <= tileY && tileY <= 68))
                    {
                        o->Scale       = 1.17f;
                        o->Position[0] = 7620;
                        o->Position[1] = 6740;
                    }
                    else if ((18 <= tileX && tileX <= 20) && (64 <= tileY && tileY <= 66))
                    {
                        o->Position[0] = 1950;
                        o->Position[1] = 6500;
                    }
                    else if ((36 <= tileX && tileX <= 38) && (92 <= tileY && tileY <= 94))
                    {
                        o->Scale       = 1.1f;
                        o->Position[0] = 3770;
                        o->Position[1] = 9250;
                    }
                    else if ((54 <= tileX && tileX <= 56) && (153 <= tileY && tileY <= 155))
                    {
                        o->Scale       = 1.15f;
                        o->Position[0] = 5515;
                        o->Position[1] = 15350;
                    }
                    else if ((106 <= tileX && tileX <= 108) && (111 <= tileY && tileY <= 113))
                    {
                        o->Scale       = 1.05f;
                        o->Position[0] = 10830;
                        o->Position[1] = 11180;
                    }
                }
                break;
                case WD_71EMPIREGUARDIAN3: {
                    if ((145 <= tileX && tileX <= 147) && (190 <= tileY && tileY <= 192))
                    {
                        o->Scale       = 1.28f;
                        o->Position[0] = 14700;
                        o->Position[1] = 19140;
                    }
                    else if ((88 <= tileX && tileX <= 90) && (194 <= tileY && tileY <= 196))
                    {
                        o->Scale       = 1.10f;
                        o->Position[0] = 9010;
                        o->Position[1] = 19580;
                    }
                    else if ((221 <= tileX && tileX <= 223) && (133 <= tileY && tileY <= 135))
                    {
                        o->Scale       = 1.1f;
                        o->Position[0] = 22300;
                        o->Position[1] = 13360;
                    }
                    else if ((222 <= tileX && tileX <= 224) && (192 <= tileY && tileY <= 194))
                    {
                        o->Scale       = 1.1f;
                        o->Position[0] = 22305;
                        o->Position[1] = 19280;
                    }
                    else if ((166 <= tileX && tileX <= 168) && (216 <= tileY && tileY <= 218))
                    {
                        o->Scale       = 1.23f;
                        o->Position[0] = 16720;
                        o->Position[1] = 21750;
                    }
                }
                break;
            }

            if (o->CurrentAction != MONSTER01_DIE)
            {
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }
        }
            return true;
        case MODEL_STATUE: {
            if (o->CurrentAction != MONSTER01_DIE)
            {
                b->RenderBody(RENDER_TEXTURE, o->Alpha, o->BlendMesh, o->BlendMeshLight, o->BlendMeshTexCoordU,
                              o->BlendMeshTexCoordV, o->HiddenMesh);
            }
        }
            return true;
    }

    return false;
}
