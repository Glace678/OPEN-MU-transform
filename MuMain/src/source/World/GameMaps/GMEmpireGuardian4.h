// GMEmpireGuardian4.h: interface for the GMEmpireGuardian4 class.
//////////////////////////////////////////////////////////////////////
#pragma once

#include "World/MapInfra/w_BaseMap.h"

class GMEmpireGuardian4;
using GMEmpireGuardian4Ptr = std::shared_ptr<GMEmpireGuardian4>;
class GMEmpireGuardian4 : public BaseMap
{
public:
    static GMEmpireGuardian4Ptr Make();
    virtual ~GMEmpireGuardian4();

public:
    virtual bool CreateObject(OBJECT* o);
    virtual bool MoveObject(OBJECT* o);
    virtual bool RenderObjectVisual(OBJECT* o, BMD* b);
    virtual bool RenderObjectMesh(OBJECT* o, BMD* b, bool ExtraMon = 0);
    virtual void RenderAfterObjectMesh(OBJECT* o, BMD* b, bool ExtraMon = 0);
    virtual void RenderFrontSideVisual();
    bool         RenderMonster(OBJECT* o, BMD* b, bool ExtraMon = 0);

public:
    virtual CHARACTER* CreateMonster(int iType, int PosX, int PosY, int Key);
    virtual bool       MoveMonsterVisual(OBJECT* o, BMD* b);
    virtual void       MoveBlurEffect(CHARACTER* c, OBJECT* o, BMD* b);
    virtual bool       RenderMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b);
    virtual bool       AttackEffectMonster(CHARACTER* c, OBJECT* o, BMD* b);
    virtual bool       SetCurrentActionMonster(CHARACTER* c, OBJECT* o);
    bool               MoveMonsterVisual(CHARACTER* c, OBJECT* o, BMD* b);

public:
    virtual bool PlayMonsterSound(OBJECT* o);
    virtual void PlayObjectSound(OBJECT* o);
    void         PlayBGM();

public:
    void ResetMapRuntimeState() override;
    void Destroy();

public:  //Weather
    void SetWeather(int weather);

private:

    struct Runtime
    {
        float animationFrame = 0.0f;
        bool rageBossgaion = false;
        bool rageJerint = false;
    };
    Runtime m_runtime;

protected:
    GMEmpireGuardian4();
};
