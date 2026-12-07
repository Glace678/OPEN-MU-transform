// w_MapProcess.cpp: implementation of the MapProcess class.
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include <stdexcept>
#include "World/MapInfra/w_MapProcess.h"
#include "World/MapInfra/w_MapHeaders.h"

MapProcessPtr g_MapProcess;

MapProcess& TheMapProcess()
{
    assert(g_MapProcess);
    return *g_MapProcess;
}

MapProcessPtr MapProcess::Make()
{
    MapProcessPtr mapprocess(new MapProcess);
    mapprocess->Init();
    return mapprocess;
}

MapProcess::MapProcess() {}

MapProcess::~MapProcess()
{
    Destroy();
}

void MapProcess::Init()
{
    SEASON4A::CGM_RaklionPtr raklion = SEASON4A::CGM_Raklion::Make();
    raklion->AddMapIndex(WD_57ICECITY);
    raklion->AddMapIndex(WD_58ICECITY_BOSS);
    Register(raklion);

    CGMSantaTownPtr santatown = CGMSantaTown::Make();
    santatown->AddMapIndex(WD_62SANTA_TOWN);
    Register(santatown);

    CGM_PK_FieldPtr pkfield = CGM_PK_Field::Make();
    pkfield->AddMapIndex(WD_63PK_FIELD);
    Register(pkfield);

    CGMDuelArenaPtr duelarena = CGMDuelArena::Make();
    duelarena->AddMapIndex(WD_64DUELARENA);
    Register(duelarena);

    CGMDoppelGanger1Ptr doppelganger1 = CGMDoppelGanger1::Make();
    doppelganger1->AddMapIndex(WD_65DOPPLEGANGER1);
    Register(doppelganger1);

    CGMDoppelGanger2Ptr doppelganger2 = CGMDoppelGanger2::Make();
    doppelganger2->AddMapIndex(WD_66DOPPLEGANGER2);
    Register(doppelganger2);

    CGMDoppelGanger3Ptr doppelganger3 = CGMDoppelGanger3::Make();
    doppelganger3->AddMapIndex(WD_67DOPPLEGANGER3);
    Register(doppelganger3);

    CGMDoppelGanger4Ptr doppelganger4 = CGMDoppelGanger4::Make();
    doppelganger4->AddMapIndex(WD_68DOPPLEGANGER4);
    Register(doppelganger4);

    GMEmpireGuardian1Ptr empireguardian1 = GMEmpireGuardian1::Make();
    empireguardian1->AddMapIndex(WD_69EMPIREGUARDIAN1);
    Register(empireguardian1);

    GMEmpireGuardian2Ptr empireguardian2 = GMEmpireGuardian2::Make();
    empireguardian2->AddMapIndex(WD_70EMPIREGUARDIAN2);
    Register(empireguardian2);

    GMEmpireGuardian3Ptr empireguardian3 = GMEmpireGuardian3::Make();
    empireguardian3->AddMapIndex(WD_71EMPIREGUARDIAN3);
    Register(empireguardian3);

    GMEmpireGuardian4Ptr empireguardian4 = GMEmpireGuardian4::Make();
    empireguardian4->AddMapIndex(WD_72EMPIREGUARDIAN4);
    Register(empireguardian4);

    GMUnitedMarketPlacePtr unitedMarketPlace = GMUnitedMarketPlace::Make();
    unitedMarketPlace->AddMapIndex(WD_79UNITEDMARKETPLACE);
    Register(unitedMarketPlace);

#ifdef ASG_ADD_MAP_KARUTAN
    CGMKarutan1Ptr karutan1 = CGMKarutan1::Make();
    karutan1->AddMapIndex(WD_80KARUTAN1);
    karutan1->AddMapIndex(WD_81KARUTAN2);
    Register(karutan1);
#endif  // ASG_ADD_MAP_KARUTAN
}

void MapProcess::ResetMapRuntimeState()
{
    battleCastle::ResetRuntimeState();
    ResetHellasRuntimeState();
    M34CryWolf1st::ResetRuntimeState();
    m_maps.ForEachOwner([](BaseMap& map) { map.ResetMapRuntimeState(); });
}

void MapProcess::Destroy()
{
    m_maps.Clear();
}

bool MapProcess::FindMap(ENUM_WORLD type)
{
    return m_maps.Find(type) != nullptr;
}

BaseMap& MapProcess::FindBaseMap(int type)
{
    if (auto* map = m_maps.Find(type))
        return *map;

    throw std::out_of_range("MapProcess::FindBaseMap: requested world type is not registered");
}

BaseMap* MapProcess::ActiveMap() const noexcept
{
    return m_maps.Find(gMapManager.WorldActive);
}

void MapProcess::Register(std::shared_ptr<BaseMap> map)
{
    if (!map || map->WorldIndices().empty())
        throw std::invalid_argument("MapProcess::Register: map must have declared world indices");

    const auto worlds = map->WorldIndices();
    for (const auto world : worlds)
    {
        if (world < 0 || world >= NUM_WD)
            throw std::invalid_argument("MapProcess::Register: world index is out of range");
        if (FindMap(world))
            return;
    }

    m_maps.Register(std::move(map), worlds);
}

void MapProcess::UnRegister(ENUM_WORLD type)
{
    m_maps.Unregister(type);
}

BaseMap& MapProcess::GetMap(int type)
{
    return FindBaseMap(type);
}

bool MapProcess::LoadMapData()
{
    auto* map = ActiveMap();
    return map && map->LoadMapData();
}

bool MapProcess::CreateObject(OBJECT* o)
{
    auto* map = ActiveMap();
    return map && map->CreateObject(o);
}

bool MapProcess::MoveObject(OBJECT* o)
{
    auto* map = ActiveMap();
    if (!map)
        return false;

    map->PlayObjectSound(o);
    return map->MoveObject(o);
}

bool MapProcess::RenderObjectVisual(OBJECT* o, BMD* b)
{
    auto* map = ActiveMap();
    return map && map->RenderObjectVisual(o, b);
}

bool MapProcess::RenderObjectMesh(OBJECT* o, BMD* b, bool extraMonster)
{
    auto* map = ActiveMap();
    return map && map->RenderObjectMesh(o, b, extraMonster);
}

void MapProcess::RenderAfterObjectMesh(OBJECT* o, BMD* b, bool extraMonster)
{
    if (auto* map = ActiveMap())
        map->RenderAfterObjectMesh(o, b, extraMonster);
}

void MapProcess::RenderFrontSideVisual()
{
    if (auto* map = ActiveMap())
        map->RenderFrontSideVisual();
}

CHARACTER* MapProcess::CreateMonster(int type, int x, int y, int key)
{
    if (auto* map = ActiveMap())
        return map->CreateMonster(type, x, y, key);

    return nullptr;
}

bool MapProcess::MoveMonsterVisual(OBJECT* o, BMD* b)
{
    auto* map = ActiveMap();
    return map && map->MoveMonsterVisual(o, b);
}

void MapProcess::MoveBlurEffect(CHARACTER* c, OBJECT* o, BMD* b)
{
    if (auto* map = ActiveMap())
        map->MoveBlurEffect(c, o, b);
}

bool MapProcess::RenderMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b)
{
    auto* map = ActiveMap();
    return map && map->RenderMonsterVisual(c, o, b);
}

bool MapProcess::AttackEffectMonster(CHARACTER* c, OBJECT* o, BMD* b)
{
    auto* map = ActiveMap();
    return map && map->AttackEffectMonster(c, o, b);
}

bool MapProcess::SetCurrentActionMonster(CHARACTER* c, OBJECT* o)
{
    auto* map = ActiveMap();
    return map && map->SetCurrentActionMonster(c, o);
}

bool MapProcess::PlayMonsterSound(OBJECT* o)
{
    auto* map = ActiveMap();
    return map && map->PlayMonsterSound(o);
}

bool MapProcess::ReceiveMapMessage(BYTE code, BYTE subcode, BYTE* data)
{
    auto* map = ActiveMap();
    return map && map->ReceiveMapMessage(code, subcode, data);
}
