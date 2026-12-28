// Purpose: Provide a minimal CSkillEffectMgr projection for Render::Effects::OwnerLease.
// Entry points: g_SkillEffects.GetEffect(int).
// Collaborators: Production Render/Effects/OwnerLease.cpp and Render/Effects/EffectLimits.h.
// Invariant: Skill effect slots are contiguous so SlotIndex bounds-checks match production.
#pragma once

class CSkillEffectMgr
{
public:
    OBJECT* GetEffect(int index) { return &m_SkillEffects[index]; }

private:
    OBJECT m_SkillEffects[MAX_SKILL_EFFECTS]{};
};

extern CSkillEffectMgr g_SkillEffects;
