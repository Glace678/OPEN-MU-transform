//////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////
#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include "PetEntityRefs.h"
#include "PetFixedStep.h"
#include "PetMotionRandom.h"

#include "Render/Models/ZzzBMD.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzObject.h"
#include "Engine/Object/ZzzCharacter.h"

class CSPetSystem
{
protected:
    GameLogic::Pets::CharacterOwnerLease m_ownerLease;
    GameLogic::Entity::SlotLease m_targetLease;
    GameLogic::Pets::PetMotionRandom m_motionRandom;
    CHARACTER                  m_PetCharacter;
    PET_TYPE                   m_PetType;
    PET_INFO*                  m_pPetInfo;
    std::uint8_t               m_byCommand;
    std::unique_ptr<vec34_t[]> m_BoneTransforms;

public:
    CSPetSystem();
    virtual ~CSPetSystem();

    PET_TYPE GetPetType(void) { return m_PetType; }
    void     SetPetInfo(PET_INFO* pPetInfo) { m_pPetInfo = pPetInfo; };

    virtual void MovePet(void)                               = 0;
    virtual void CalcPetInformation(const PET_INFO& Petinfo) = 0;
    virtual void RenderPetInventory(void)                    = 0;
    virtual void RenderPet(int PetState = 0)                 = 0;

    virtual void Eff_LevelUp(void)   = 0;
    virtual void Eff_LevelDown(void) = 0;

    void CreatePetPointer(int Type, unsigned char PositionX, unsigned char PositionY, float Rotation);
    bool PlayAnimation(OBJECT* o);

    void MoveInventory(void);
    void RenderInventory(void);

    void SetAI(int AI);
    void SetCommand(int Key, std::uint8_t cmd);
    void SetAttack(int Key, int attackType);

    int GetObjectType() { return m_PetCharacter.Object.Type; }
};

class CSPetDarkSpirit : public CSPetSystem
{
private:
    CHARACTER* ResolvePetTarget();
    void StepPet(CHARACTER& owner, CHARACTER* target);
    void UpdatePetDisposition(CHARACTER& owner, CHARACTER* target);
    void StartPetPerch(const OBJECT& owner);
    void UpdatePetAnimation();
    void StepFlight(CHARACTER& owner, BMD& ownerModel, vec3_t targetPosition, float distanceSquared);
    void UpdateFlightSpeed(float height, bool distant);
    void StepAttack(vec3_t targetPosition, float distanceSquared);
    void StepLanding(OBJECT& owner, BMD& ownerModel);
    void RecallIfSeparated(OBJECT& owner);
    void DrawPendingMagicImpact(OBJECT& object);
    GameLogic::Pets::FixedClock m_moveClock;
    std::optional<GameLogic::Pets::RenderPose> m_previousPose;
    GameLogic::Entity::SlotLease m_pendingMagicImpact;

public:
    CSPetDarkSpirit(CHARACTER* c);
    virtual ~CSPetDarkSpirit(void);

    virtual void MovePet(void);
    virtual void CalcPetInformation(const PET_INFO& Petinfo);
    virtual void RenderPetInventory(void);
    virtual void RenderPet(int PetState = 0);

    virtual void Eff_LevelUp(void);
    virtual void Eff_LevelDown(void);

    void AttackEffect(CHARACTER* c, OBJECT* o);
    void RenderCmdType(void);
};
