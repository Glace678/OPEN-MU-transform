//////////////////////////////////////////////////////////////////////////
//  CSParts.h
//////////////////////////////////////////////////////////////////////////
#ifndef __CSPARTS_H__
#define __CSPARTS_H__

#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"

class CSIPartsMDL
{
protected:
    OBJECT m_pObj;
    int    m_iBoneNumber;
    vec3_t m_vOffset;
    int    m_etcPart = 0;

public:
    CSIPartsMDL(void) : m_iBoneNumber(-1) {};
    virtual ~CSIPartsMDL()               = default;
    virtual void   IStep(CHARACTER* c)   = 0;
    virtual void   IRender(CHARACTER* c) = 0;
    inline OBJECT* GetObject() { return &m_pObj; }
    inline int     GetEtcPart() const { return m_etcPart; }
    inline void    SetEtcPart(int etcPart) { m_etcPart = etcPart; }
};

class CSParts : public CSIPartsMDL
{
public:
    CSParts(int Type, int BoneNumber, bool bBillBoard = false, float x = 0.f, float y = 0.f, float z = 0.f,
            float ax = 0.f, float ay = 0.f, float az = 0.f);
    void IStep(CHARACTER* c) override;
    void IRender(CHARACTER* c) override;
};

class CSAnimationParts : public CSIPartsMDL
{
public:
    CSAnimationParts(int Type, int BoneNumber, bool bBillBoard = false, float x = 0.f, float y = 0.f, float z = 0.f,
                     float ax = 0.f, float ay = 0.f, float az = 0.f);
    void Animation(CHARACTER* c);
    void IStep(CHARACTER* c) override;
    void IRender(CHARACTER* c) override;
};

class CSParts2D : public CSIPartsMDL
{
public:
    CSParts2D(int Type, int SubType, int BoneNumber, float x = 0.f, float y = 0.f, float z = 0.f);
    void IStep(CHARACTER* c) override;
    void IRender(CHARACTER* c) override;
};

void CreatePartsFactory(CHARACTER* c);
void StepParts(CHARACTER* c);
void RenderParts(CHARACTER* c);
void DeleteParts(CHARACTER* c);

#endif  // __CSPARTS_H__
