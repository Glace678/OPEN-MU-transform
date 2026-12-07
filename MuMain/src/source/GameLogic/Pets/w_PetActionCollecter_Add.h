// w_PetActionCollecter_Add.h: interface for the PetActionStand class.
//////////////////////////////////////////////////////////////////////

#ifdef PJH_ADD_PANDA_PET

#include "w_PetAction.h"
#include "Render/Models/ZzzBMD.h"
#include "w_PetActionCollecter.h"

#pragma once

class PetActionCollecterAdd;
using PetActionCollecterAddPtr = std::shared_ptr<PetActionCollecterAdd>;
class PetActionCollecterAdd : public PetAction
{
public:
    static PetActionCollecterAddPtr Make();
    std::shared_ptr<PetAction> NewInstance() const override { return Make(); }
    virtual ~PetActionCollecterAdd();
    virtual bool Release(OBJECT* obj, CHARACTER* Owner);

public:
    virtual bool Model(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender);
    virtual bool Move(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender);
    virtual bool Effect(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender);
    virtual bool Sound(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender);

    //test
    void FindZen(OBJECT* obj, double tickMs);

public:
    typedef std::list<RootingItem> ItemList;
    enum ActionState
    {
        eAction_Stand  = 0,
        eAction_Move   = 1,
        eAction_Get    = 2,
        eAction_Return = 3,

        eAction_End_NotUse,
    };

protected:
    PetActionCollecterAdd();

    //test

    //ItemList m_ItemList;
    RootingItem m_RootItem;
    bool        m_isRooting;

    double       m_dwSendDelayTime;
    double       m_dwRootingTime;
    double       m_dwRoundCountDelay;
    ActionState m_state;

    double m_fRadWidthStand;
    double m_fRadWidthGet;

    //test
};
#endif  //PJH_ADD_PANDA_PET

class PetActionCollecterSkeleton;
using PetActionCollecterSkeletonPtr = std::shared_ptr<PetActionCollecterSkeleton>;
class PetActionCollecterSkeleton : public PetActionCollecterAdd
{
public:
    static PetActionCollecterSkeletonPtr Make();
    std::shared_ptr<PetAction> NewInstance() const override { return Make(); }
    virtual ~PetActionCollecterSkeleton();
    virtual bool Release(OBJECT* obj, CHARACTER* Owner);

public:
    virtual bool Move(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender);
    virtual bool Effect(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender);

protected:
    PetActionCollecterSkeleton();

    BOOL m_bIsMoving;
};
