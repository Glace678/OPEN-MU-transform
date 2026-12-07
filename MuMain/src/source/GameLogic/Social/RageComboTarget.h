// Purpose: Bind the delayed hits of a local rage fighter combo to its first cast.
// Entry points: Capture and Resolve.
// Collaborators: Character slot leases and the halfway animation dispatcher.
// Invariant: No live or newly recycled index can change the original cast target.
#pragma once

#include "GameLogic/Pets/PetEntityRefs.h"

namespace GameLogic::Social
{
class RageComboTarget
{
public:
    static RageComboTarget Capture(const CHARACTER* caster, int targetIndex, int skill)
    {
        RageComboTarget combo;
        combo.m_caster = Pets::CharacterOwnerLease::Capture(caster);
        combo.m_target = Pets::CaptureCharacter(targetIndex);
        combo.m_skill = skill;
        return combo;
    }

    [[nodiscard]] CHARACTER* Resolve(const CHARACTER* caster, int targetIndex, int skill) const
    {
        if (!caster || m_caster.Resolve() != caster || m_target.Index() != targetIndex || m_skill != skill)
            return nullptr;
        return Pets::ResolveLivingCharacter(m_target);
    }

private:
    Pets::CharacterOwnerLease m_caster;
    Entity::SlotLease m_target;
    int m_skill = -1;
};
}
