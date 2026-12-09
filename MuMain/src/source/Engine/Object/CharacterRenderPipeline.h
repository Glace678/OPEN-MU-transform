// Purpose: Internal stage contracts and RAII draw-state guard for the decoupled character pipeline.
// Entry points: AvatarRenderScratch, ScopedCharacterDrawState, pure render stages, and 25 Hz visual step stages.
// Collaborators: ZzzCharacter.cpp, CharacterRender*.cpp, CharacterVisualStep.cpp, CharacterWeaponAndBuffAuras.cpp.
// Invariant: RenderCharacter never mutates persistent CHARACTER/OBJECT fields, advances RNG, or spawns effects.
#pragma once

#include "Engine/Object/CharacterPipelineInternal.h"
#include "Engine/Object/CharacterRosterIndex.h"

namespace Engine::Characters
{
extern CharacterRosterIndex<MAX_CHARACTERS_CLIENT> g_characterRosterIndex;

void InvalidateCharacterFrameRoster() noexcept;
void VisitCharacterVisualSlots(void (*visit)(CHARACTER&, int));
void InvalidatePreparedCharacterPose(int slot) noexcept;
void EnsureCharacterPoseEvaluated(OBJECT* object, int slot);
void DrawPetObject(CHARACTER& pet, int state);

struct CharacterEffectScratch
{
    vec3_t& relative;
    vec3_t& worldPosition;
    vec3_t& light;
};

struct AvatarRenderScratch
{
    CHARACTER* character;
    OBJECT* object;
    BMD* model;
    int select;
    bool translate;
    vec3_t& relative;
    vec3_t& position;
    vec3_t& light;
    vec3_t cloakLight;
    bool fullset = false;
    bool cloak = false;
    float luminosity = 0.f;
};

class ScopedCharacterDrawState
{
public:
    ScopedCharacterDrawState(CHARACTER* c, OBJECT* o) noexcept
        : m_character(c),
          m_object(o),
          m_weapon0LinkBone(c->Weapon[0].LinkBone),
          m_weapon1LinkBone(c->Weapon[1].LinkBone),
          m_hideShadow(c->HideShadow),
          m_enableShadow(o->EnableShadow),
          m_enableBoneMatrix(o->EnableBoneMatrix),
          m_hiddenMesh(o->HiddenMesh),
          m_blendMesh(o->BlendMesh),
          m_type(o->Type),
          m_bounds(o->OBB),
          m_blendMeshLight(o->BlendMeshLight),
          m_alpha(o->Alpha),
          m_scale(o->Scale),
          m_animationFrame(o->AnimationFrame)
    {
        VectorCopy(c->Light, m_characterLight);
        VectorCopy(o->Position, m_position);
    }

    ~ScopedCharacterDrawState() noexcept
    {
        VectorCopy(m_characterLight, m_character->Light);
        m_character->Weapon[0].LinkBone = m_weapon0LinkBone;
        m_character->Weapon[1].LinkBone = m_weapon1LinkBone;
        m_character->HideShadow = m_hideShadow;
        m_object->EnableShadow = m_enableShadow;
        m_object->EnableBoneMatrix = m_enableBoneMatrix;
        m_object->HiddenMesh = m_hiddenMesh;
        m_object->BlendMesh = m_blendMesh;
        m_object->Type = m_type;
        m_object->OBB = m_bounds;
        m_object->BlendMeshLight = m_blendMeshLight;
        m_object->Alpha = m_alpha;
        m_object->Scale = m_scale;
        m_object->AnimationFrame = m_animationFrame;
        VectorCopy(m_position, m_object->Position);
    }

    ScopedCharacterDrawState(const ScopedCharacterDrawState&) = delete;
    ScopedCharacterDrawState& operator=(const ScopedCharacterDrawState&) = delete;

private:
    CHARACTER* m_character;
    OBJECT* m_object;
    vec3_t m_characterLight{};
    vec3_t m_position{};
    BYTE m_weapon0LinkBone;
    BYTE m_weapon1LinkBone;
    bool m_hideShadow;
    bool m_enableShadow;
    bool m_enableBoneMatrix;
    int m_hiddenMesh;
    int m_blendMesh;
    short m_type;
    OBB_t m_bounds;
    float m_blendMeshLight;
    float m_alpha;
    float m_scale;
    float m_animationFrame;
};

// Pure read-only render stages (zero state retention, zero RNG, zero effect/particle/sound births)
bool PrepareCharacterRenderBasePure(AvatarRenderScratch& scratch);
void RenderCharacterMonsterOrFestivalMeshesPure(AvatarRenderScratch& scratch);
void ChooseCharacterCapeColorPure(AvatarRenderScratch& scratch);
void SetCharacterLightingPure(AvatarRenderScratch& scratch);
void ApplyCharacterSpecialModelShadingPure(AvatarRenderScratch& scratch);
void ApplyHeroEquipmentBuffTintPure(AvatarRenderScratch& scratch);
void RenderAvatarBodyAndCostumePure(AvatarRenderScratch& scratch);
void RenderCharacterCapeAndClassMarkPure(AvatarRenderScratch& scratch);
void ApplyCharacterBloodCastleAndMurdererTintPure(AvatarRenderScratch& scratch);
void RenderCharacterBackAndHandEquipmentPure(AvatarRenderScratch& scratch);

// Fixed-step 25 Hz visual simulation stages
void RunCharacterVisualStep();
void StepCriticalDamageWeaponAura(AvatarRenderScratch& scratch);
void StepHeldWeaponAmbientGlow(AvatarRenderScratch& scratch, const PART_t* w);
void StepBackImpVisuals(CHARACTER* c, OBJECT* o);
void StepCharacterModelBuffs(AvatarRenderScratch& scratch);
void UpdateEquippedWeaponAnimationState(OBJECT* o, PART_t* w);
bool ShouldBindBackWeaponForCharacter(CHARACTER* c, OBJECT* o);
}
