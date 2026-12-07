// Purpose: resolve logical map capabilities and shared asset numbers.
// Entry points: CMapManager capability queries.
// Collaborators: the world enum and asset manifests.
// Invariant: special event worlds share the same data files as before.
#include "stdafx.h"
#include "World/MapInfra/MapManager.h"
#include "World/MapInfra/WorldMetadata.h"

bool CMapManager::InChaosCastle(int iMap)
{
    if (iMap == -1)
    {
        iMap = this->WorldActive;
    }

    if ((iMap >= WD_18CHAOS_CASTLE && iMap <= WD_18CHAOS_CASTLE_END) || iMap == WD_53CAOSCASTLE_MASTER_LEVEL)
    {
        return true;
    }

    return false;
}

bool CMapManager::InBloodCastle(int iMap)
{
    if (iMap == -1)
    {
        iMap = this->WorldActive;
    }

    if ((iMap >= WD_11BLOODCASTLE1 && iMap <= WD_11BLOODCASTLE_END) || iMap == WD_52BLOODCASTLE_MASTER_LEVEL)
    {
        return true;
    }

    return false;
}

bool CMapManager::InDevilSquare()
{
    return WD_9DEVILSQUARE == this->WorldActive;
}

bool CMapManager::InHellas(int iMap)
{
    if (iMap == -1)
    {
        iMap = this->WorldActive;
    }

    return ((iMap >= WD_24HELLAS && iMap <= WD_24HELLAS_END) || (iMap == WD_24HELLAS_7));
}

bool CMapManager::InHiddenHellas(int iMap)
{
    if (iMap == -1)
    {
        iMap = this->WorldActive;
    }

    return iMap == WD_24HELLAS_7;
}

bool CMapManager::IsPKField()
{
    return this->WorldActive == WD_63PK_FIELD;
}

bool CMapManager::IsCursedTemple()
{
    return this->WorldActive >= WD_45CURSEDTEMPLE_LV1 && this->WorldActive <= WD_45CURSEDTEMPLE_LV6;
}

bool CMapManager::IsEmpireGuardian1()
{
    return this->WorldActive == WD_69EMPIREGUARDIAN1;
}

bool CMapManager::IsEmpireGuardian2()
{
    return this->WorldActive == WD_70EMPIREGUARDIAN2;
}

bool CMapManager::IsEmpireGuardian3()
{
    return this->WorldActive == WD_71EMPIREGUARDIAN3;
}

bool CMapManager::IsEmpireGuardian4()
{
    if (this->WorldActive == WD_72EMPIREGUARDIAN4 || this->WorldActive == WD_73NEW_LOGIN_SCENE ||
        this->WorldActive == WD_74NEW_CHARACTER_SCENE)
    {
        return true;
    }
    return false;
}

bool CMapManager::IsEmpireGuardian()
{
    if (this->IsEmpireGuardian1() == false && this->IsEmpireGuardian2() == false &&
        this->IsEmpireGuardian3() == false && this->IsEmpireGuardian4() == false)
    {
        return false;
    }

    return true;
}

bool CMapManager::InBattleCastle(int iMap)
{
    if (iMap == -1)
    {
        iMap = this->WorldActive;
    }

    return iMap == WD_30BATTLECASTLE;
}

namespace World::Maps
{
int AssetWorldNumber(CMapManager& manager, int requestedMap)
{
    if (manager.InBloodCastle(requestedMap))
        return WD_11BLOODCASTLE1 + 1;
    if (manager.InHellas(requestedMap))
        return WD_24HELLAS + 1;
    if (manager.InChaosCastle(requestedMap))
        return WD_18CHAOS_CASTLE + 1;
    if (manager.IsCursedTemple())
        return WD_45CURSEDTEMPLE_LV1 + 2;

    return manager.WorldActive + 1;
}
}
