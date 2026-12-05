// Purpose: maintain map-object spatial blocks and object-placement file I/O.
// Entry points: CreateObject, DeleteObject, OpenObjects and SaveObjects.
// Dependencies: ObjectBlock, map-specific setup and Data::WorldObjects::ObjectPlacementData.
// Invariant: preserve traversal order, world-to-tile mapping, and the existing file contract.
// Object positions are world units; serialized coordinates are placement records.

#include "stdafx.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "Render/Effects/ZzzEffect.h"
#include "Core/IO/BinaryFile.h"
#include "Data/World/ObjectPlacementData.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Events/w_CursedTemple.h"
#include "Render/Models/ZzzBMD.h"
#include "Render/Terrain/ZzzLodTerrain.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/w_MapHeaders.h"
#include <limits>
#include <memory>
#include <SDL3/SDL_log.h>

extern int g_iTotalObj;

void CreateOperate(OBJECT* Owner)
{
    for (int i = 0; i < MAX_OPERATES; i++)
    {
        OPERATE* o = &Operates[i];
        if (!o->Live)
        {
            o->Live  = true;
            o->Owner = Owner;
            return;
        }
    }
}

OBJECT* CreateObject(int Type, vec3_t Position, vec3_t Angle, float Scale)
{
    int i = (int)(Position[0] / (16 * TERRAIN_SCALE));
    int j = (int)(Position[1] / (16 * TERRAIN_SCALE));
    if (i < 0 || j < 0 || i >= 16 || j >= 16)
        return NULL;

    BYTE          Block = i * 16 + j;
    OBJECT_BLOCK* ob    = &ObjectBlock[Block];
    auto*         o     = new OBJECT;

    o->Initialize();

    if (ob->Head == NULL)
    {
        o->Prior = NULL;
        o->Next  = NULL;
        ob->Head = o;
        ob->Tail = o;
    }
    else
    {
        ob->Tail->Next = o;
        o->Prior       = ob->Tail;
        o->Next        = NULL;
        ob->Tail       = o;
    }
    o->Live             = true;
    o->Visible          = false;
    o->AlphaEnable      = false;
    o->LightEnable      = true;
    o->ContrastEnable   = false;
    o->EnableBoneMatrix = false;

    o->m_bCollisionCheck = false;

    o->Type                = Type;
    o->Scale               = Scale;
    o->Alpha               = 1.f;
    o->AlphaTarget         = 1.f;
    o->Velocity            = 0.16f;
    o->ShadowScale         = 50.f;
    o->HiddenMesh          = -1;
    o->CurrentAction       = 0;
    o->PriorAction         = 0;
    o->AnimationFrame      = 0.f;
    o->PriorAnimationFrame = 0.f;
    o->Block               = Block;
    o->BlendMesh           = -1;
    o->BlendMeshLight      = 1.f;
    o->BlendMeshTexCoordU  = 0.f;
    o->BlendMeshTexCoordV  = 0.f;
    g_CharacterClearBuff(o);
    o->CollisionRange          = -30.f;
    o->Timer                   = 0.f;
    o->m_bpcroom               = FALSE;
    o->m_bRenderAfterCharacter = false;

    VectorCopy(Position, o->Position);
    VectorCopy(Position, o->StartPosition);
    VectorCopy(Angle, o->Angle);
    Vector(0.f, 0.f, 0.f, o->Light);
    Vector(0.f, 0.f, 0.f, o->HeadAngle);
    Vector(0.f, 0.f, 0.f, o->Direction);
    Vector(-40.f, -40.f, 0.f, o->BoundingBoxMin);
    Vector(40.f, 40.f, 80.f, o->BoundingBoxMax);
    if (SceneFlag == LOG_IN_SCENE || SceneFlag == CHARACTER_SCENE)
    {
        switch (Type)
        {
            case MODEL_SHIP:
                o->Scale = 0.8f;
                Vector(0.2f, 0.2f, 0.2f, o->Light);
                o->LightEnable = true;
                break;
            case MODEL_WAVEBYSHIP:
                o->Scale          = 0.8f;
                o->BlendMesh      = 0;
                o->BlendMeshLight = 1.f;
                Vector(1.f, 1.f, 1.f, o->Light);
                break;
            case MODEL_MUGAME:
                o->Scale       = 2.2f;
                o->BlendMesh   = 1;
                o->LightEnable = false;
                break;
            case MODEL_LOGO:
                o->BlendMesh      = 1;
                o->BlendMeshLight = 1.f;
                o->Scale          = 5.f;
                o->Scale          = 0.044f;
                Vector(1.f, 1.f, 1.f, o->Light);
                o->LightEnable = false;
                break;
            case MODEL_LOGOSUN:
                o->Scale     = 3.f;
                o->BlendMesh = 0;
                Vector(0.5f, 0.5f, 0.5f, o->Light);
                break;
            case MODEL_LOGO + 4:
                o->BlendMesh = 10;
                Vector(1.f, 1.f, 1.f, o->Light);
                break;
            case MODEL_DRAGON:
                o->HiddenMesh = -2;
                Vector(1.f, 1.f, 1.f, o->Light);
                CreateEffect(MODEL_DRAGON, o->Position, o->Angle, o->Light, 0, o, -1, 0, 0, 0, 1.6f);
                break;
        }
    }
    switch (gMapManager.WorldActive)
    {
        case WD_0LORENCIA:
            switch (Type)
            {
                case MODEL_BRIDGE:
                    o->CollisionRange = -50.f;
                    break;
                case MODEL_HOUSE01 + 2:
                    o->BlendMesh = 4;
                    break;
                case MODEL_HOUSE01 + 3:
                    o->BlendMesh = 8;
                    break;
                case MODEL_HOUSE01 + 4:
                    o->BlendMesh = 2;
                    break;
                case MODEL_HOUSE_WALL01 + 1:
                    o->BlendMesh = 4;
                    break;
                case MODEL_WATERSPOUT:
                    o->BlendMesh = 3;
                    break;
                case MODEL_BONFIRE:
                    o->BlendMesh = 1;
                    break;
                case MODEL_CARRIAGE01:
                    o->BlendMesh = 2;
                    break;
                case MODEL_TREE01:
                case MODEL_TREE01 + 1:
                    //case MODEL_TREE01+10:
                    Vector(-150.f, -150.f, 0.f, o->BoundingBoxMin);
                    Vector(150.f, 150.f, 500.f, o->BoundingBoxMax);
                    o->Velocity = 1.f / o->Scale * 0.4f;
                    //o->AlphaEnable = true;
                    break;
                case MODEL_STREET_LIGHT:
                    o->BlendMesh = 1;
                    o->Velocity  = 0.3f;
                    break;
                case MODEL_CANDLE:
                    o->BlendMesh = 1;
                    o->Velocity  = 0.3f;
                    break;
                case MODEL_TREASURE_CHEST:
                    o->Velocity = 0.f;
                    break;
                case MODEL_SIGN01:
                case MODEL_SIGN01 + 1:
                    o->Velocity = 0.3f;
                    //CreateNpc(o);
                    break;
                case MODEL_POSE_BOX:
                    CreateOperate(o);
                    Vector(40.f, 40.f, 160.f, o->BoundingBoxMax);
                    o->HiddenMesh = -2;
                    break;
                case MODEL_TREE01 + 6:
                case MODEL_FURNITURE01 + 5:
                case MODEL_FURNITURE01 + 6:
                    CreateOperate(o);
                    break;
            }
            break;
        case WD_1DUNGEON:
            switch (Type)
            {
                case 59:
                    CreateOperate(o);
                    break;
                case 60:
                    CreateOperate(o);
                    Vector(40.f, 40.f, 160.f, o->BoundingBoxMax);
                    o->HiddenMesh = -2;
                    break;
            }
            break;
        case WD_2DEVIAS:
            switch (Type)
            {
                case MODEL_WARP: {
                    vec3_t Position;
                    Vector(o->Position[0], o->Position[1], o->Position[2] + 360.f, Position);
                    CreateEffect(MODEL_WARP, Position, o->Angle, o->Light, 1);

                    Vector(o->Position[0], o->Position[1] + 4.0f, o->Position[2] + 360.f, Position);
                    CreateEffect(MODEL_WARP2, Position, o->Angle, o->Light, 1);

                    Vector(o->Position[0], o->Position[1] + 20.0f, o->Position[2] + 360.f, Position);
                    CreateEffect(MODEL_WARP3, Position, o->Angle, o->Light, 1);
                }
                break;
                case 22:
                case 25:
                case 40:
                case 45:
                case 55:
                case 73:
                    CreateOperate(o);
                    break;
                case 91:
                    CreateOperate(o);
                    Vector(40.f, 40.f, 160.f, o->BoundingBoxMax);
                    o->HiddenMesh = -2;
                    break;
                case 19:
                case 92:
                case 93:
                    o->BlendMesh = 0;
                    break;
                case 54:
                case 56:
                    o->BlendMesh = 1;
                    break;
                case 78:
                    o->BlendMesh = 3;
                    break;
                case 20:
                case 65:
                case 88:
                case 86:
                    o->Angle[2] = (float)((int)o->Angle[2] % 360);
                    VectorCopy(o->Angle, o->HeadAngle);
                    VectorCopy(o->Position, o->HeadTargetAngle);
                    break;
                case 100:
                    o->HiddenMesh = -2;
                    break;
            }
            break;
        case WD_3NORIA:
            switch (Type)
            {
                case MODEL_WARP: {
                    vec3_t Position;
                    Vector(o->Position[0], o->Position[1], o->Position[2] + 350.f, Position);
                    CreateEffect(MODEL_WARP, Position, o->Angle, o->Light);

                    Vector(o->Position[0], o->Position[1] + 4.0f, o->Position[2] + 350.f, Position);
                    CreateEffect(MODEL_WARP2, Position, o->Angle, o->Light);

                    Vector(o->Position[0], o->Position[1] + 8.0f, o->Position[2] + 350.f, Position);
                    CreateEffect(MODEL_WARP, Position, o->Angle, o->Light);

                    Vector(o->Position[0], o->Position[1] + 12.0f, o->Position[2] + 350.f, Position);
                    CreateEffect(MODEL_WARP2, Position, o->Angle, o->Light);

                    Vector(o->Position[0], o->Position[1] + 20.0f, o->Position[2] + 350.f, Position);
                    CreateEffect(MODEL_WARP3, Position, o->Angle, o->Light);
                }
                break;
                case 8:
                    CreateOperate(o);
                    break;
                case 1:
                    o->BlendMesh = 1;
                    break;
                case 9:
                    o->BlendMesh = 3;
                    break;
                case 38:
                    CreateOperate(o);
                    o->HiddenMesh = -2;
                    break;
                case 17:
                case 37:
                    o->BlendMesh = 0;
                    break;
                case 19:
                    o->BlendMesh = 0;
                    break;
                case 18:
                    o->BlendMesh = 2;
                    break;
            }
            break;
        case WD_7ATLANSE:
            switch (Type)
            {
                case 39:
                    CreateOperate(o);
                    o->HiddenMesh = -2;
                    break;
            }
            break;
        case WD_8TARKAN:
            switch (Type)
            {
                case 78:
                    CreateOperate(o);
                    //CreateJoint(BITMAP_JOINT_ENERGY,o->Position,o->Position,o->Angle,2,o,30.f);
                    //CreateJoint(BITMAP_JOINT_ENERGY,o->Position,o->Position,o->Angle,3,o,30.f);
                    break;
            }
            break;
        case WD_55LOGINSCENE: {
            switch (Type)
            {
                case 90:
                case 86:
                    o->Position[0] = 8600.0f;
                    o->Position[1] = 25000.0f;
                    if (Type == 90)
                    {
                        o->Scale       = 110.0f;
                        o->Position[2] = 5000.0f;
                    }
                    else
                    {
                        o->Scale       = 60.0f;
                        o->Position[2] = 5000.0f;
                    }
                    Vector(0.0f, 0.0f, 0.0f, o->Angle);
                    break;
            }
            break;
        }
        default: {
            if (CreateChaosCastleObject(o) == true)
                return o;
            if (CreateHellasObject(o) == true)
                return o;
            battleCastle::CreateBattleCastleObject(o);
            M31HuntingGround::CreateHuntingGroundObject(o);
            M34CryingWolf2nd::CreateCryingWolf2ndObject(o);
            M33Aida::CreateAidaObject(o);
            M34CryWolf1st::CreateCryWolf1stObject(o);
            M37Kanturu1st::CreateKanturu1stObject(o);
            M38Kanturu2nd::Create_Kanturu2nd_Object(o);
            M39Kanturu3rd::CreateKanturu3rdObject(o);
            SEASON3A::CGM3rdChangeUp::Instance().CreateBalgasBarrackObject(o);
            SEASON3A::CGM3rdChangeUp::Instance().CreateBalgasRefugeObject(o);
            g_CursedTemple->CreateObject(o);
            SEASON3B::GMNewTown::CreateObject(o);
            SEASON3C::GMSwampOfQuiet::CreateObject(o);
            TheMapProcess().CreateObject(o);
        }
        break;
    }
    return o;
}

void DeleteObject(OBJECT* object, OBJECT_BLOCK* block)
{
    if (object == nullptr)
        return;

    OBJECT* next = object->Next;
    OBJECT* prior = object->Prior;

    if (prior != nullptr)
        prior->Next = next;
    else
        block->Head = next;

    if (next != nullptr)
        next->Prior = prior;
    else
        block->Tail = prior;

    SafeDelete(object);
}

typedef std::vector<OBJECT*>          ObjectPtrVec_t;
typedef std::map<int, ObjectPtrVec_t> SortObj_t;
void                                  SortInBlockByType()
{
    SortObj_t sortMap;
    for (int i = 0; i < 16; ++i)
    {
        for (int j = 0; j < 16; ++j)
        {
            OBJECT_BLOCK* ob = &ObjectBlock[i * 16 + j];
            OBJECT*       o  = ob->Head;
            while (1)
            {
                if (o == NULL)
                    break;
                sortMap[o->Type].push_back(o);
                o = o->Next;
            }

            o = ob->Head;
            for (SortObj_t::iterator iter = sortMap.begin(); iter != sortMap.end(); ++iter)
            {
                ObjectPtrVec_t& rObjectVec = iter->second;
                for (ObjectPtrVec_t::iterator iter2 = rObjectVec.begin(); iter2 != rObjectVec.end(); ++iter2)
                {
                    o = *iter2;
                    o = o->Next;
                }
            }

            sortMap.clear();
        }
    }
}

void DeleteObjectTile(int x, int y)
{
    constexpr auto kFreedObjectAddress = static_cast<uintptr_t>(0xdddddddd);
    for (auto& block : ObjectBlock)
    {
        auto* object = block.Head;
        while (object != nullptr && reinterpret_cast<uintptr_t>(object) != kFreedObjectAddress)
        {
            auto* next = object->Next;
            if (object->Live && static_cast<int>(object->Position[0] / TERRAIN_SCALE) == x &&
                static_cast<int>(object->Position[1] / TERRAIN_SCALE) == y)
            {
                DeleteObject(object, &block);
            }
            object = next;
        }
    }
}

namespace
{
int LoadWorldObjects(const wchar_t* fileName, bool encrypted)
{
    constexpr auto MaximumFileSize =
        4 + std::numeric_limits<std::int16_t>::max() * Data::WorldObjects::ObjectPlacementData::RecordSize;
    auto bytes = Core::IO::ReadBinaryFile(fileName, MaximumFileSize);
    if (bytes && encrypted)
    {
        std::vector<std::uint8_t> decrypted(bytes->size());
        MapFileDecrypt(decrypted.data(), bytes->data(), static_cast<int>(bytes->size()));
        bytes = std::move(decrypted);
    }

    auto parsed = bytes ? Data::WorldObjects::ObjectPlacementData::Parse(*bytes, encrypted, MAX_MODELS) : std::nullopt;
    if (!parsed)
    {
        wchar_t message[256]{};
        mu_swprintf_s(message, std::size(message), L"%ls is missing, unreadable, or contains invalid world objects.",
                      fileName ? fileName : L"<null>");
        MessageBox(g_hWnd, message, nullptr, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
        return -1;
    }

    if (encrypted)
        g_iTotalObj = static_cast<int>(parsed->objects.size());
    if (parsed->skippedObjects != 0)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Skipped %zu invalid world objects on map %u.",
                    parsed->skippedObjects, static_cast<unsigned>(parsed->mapNumber));
    for (auto& placement : parsed->objects)
        CreateObject(placement.type, placement.position.data(), placement.angle.data(), placement.scale);
    return parsed->mapNumber;
}
}

int OpenObjects(wchar_t* FileName)
{
    return LoadWorldObjects(FileName, false);
}

int OpenObjectsEnc(wchar_t* FileName)
{
    return LoadWorldObjects(FileName, true);
}

bool SaveObjects(wchar_t* FileName, int iMapNumber)
{
    Data::WorldObjects::ObjectPlacementData data;
    data.mapNumber = static_cast<std::uint8_t>(iMapNumber);
    for (const auto& block : ObjectBlock)
    {
        for (auto* object = block.Head; object != nullptr; object = object->Next)
        {
            if (!object->Live)
                continue;
            Data::WorldObjects::ObjectPlacementData::Placement placement;
            placement.type = static_cast<std::uint16_t>(object->Type);
            std::copy_n(object->Position, placement.position.size(), placement.position.begin());
            std::copy_n(object->Angle, placement.angle.size(), placement.angle.begin());
            placement.scale = object->Scale;
            data.objects.push_back(placement);
        }
    }

    auto bytes = data.Serialize(MAX_MODELS);
    if (!bytes)
        return false;
    std::vector<std::uint8_t> encrypted(bytes->size());
    MapFileEncrypt(encrypted.data(), bytes->data(), static_cast<int>(bytes->size()));

    using FileHandle = std::unique_ptr<FILE, decltype(&fclose)>;
    FileHandle file(_wfopen(FileName, L"wb"), &fclose);
    return file && fwrite(encrypted.data(), 1, encrypted.size(), file.get()) == encrypted.size() &&
           fflush(file.get()) == 0;
}

void SaveTrapObjects(wchar_t* FileName)
{
    FILE* fp = _wfopen(FileName, L"wt");
    if (fp == nullptr)
        return;
    fwprintf(fp, L"0\n");
    for (int i = 0; i < 16; i++)
    {
        for (int j = 0; j < 16; j++)
        {
            OBJECT_BLOCK* ob = &ObjectBlock[i * 16 + j];
            OBJECT*       o  = ob->Head;
            while (1)
            {
                if (o != NULL)
                {
                    if ((gMapManager.WorldActive == WD_1DUNGEON && (o->Type == 39 || o->Type == 40 || o->Type == 51)) ||
                        (gMapManager.WorldActive == WD_4LOSTTOWER && (o->Type == 25)))
                    {
                        int Type = 0;
                        switch (o->Type)
                        {
                            case 39:
                                Type = 100;
                                break;
                            case 40:
                                Type = 101;
                                break;
                            case 51:
                                Type = 102;
                                break;
                            case 25:
                                Type = 103;
                                break;
                        }
                        fwprintf(fp, L"%4d %4d 0 %4d %4d %4d\n", Type, gMapManager.WorldActive,
                                 (BYTE)(o->Position[0] / TERRAIN_SCALE), (BYTE)(o->Position[1] / TERRAIN_SCALE),
                                 (BYTE)((o->Angle[2] + 22.5f) / 360.f * 8.f + 1.f) % 8);
                    }
                    if (o->Next == NULL)
                        break;
                    o = o->Next;
                }
                else
                    break;
            }
        }
    }
    fwprintf(fp, L"end\n");
    fclose(fp);
}
