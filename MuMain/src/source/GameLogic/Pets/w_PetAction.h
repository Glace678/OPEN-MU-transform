// w_PetAction.h: interface for the PetAction class.
//////////////////////////////////////////////////////////////////////

#include "Render/Models/ZzzBMD.h"
#pragma once

#include <memory>

class PetAction
{
public:
    PetAction() {}
    virtual ~PetAction() {}
    virtual std::shared_ptr<PetAction> NewInstance() const { return {}; }
    virtual bool Release(OBJECT* obj, CHARACTER* Owner) { return false; }

public:
    virtual bool Model(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender) { return false; }
    virtual bool Move(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender) { return false; }
    virtual bool Effect(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender) { return false; }
    virtual bool Sound(OBJECT* obj, CHARACTER* Owner, int targetKey, double tick, bool bForceRender) { return false; }
};
