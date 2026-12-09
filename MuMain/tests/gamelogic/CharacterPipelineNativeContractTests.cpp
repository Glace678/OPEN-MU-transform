// Exercise linked MuClient roster lifecycle, overflow teardown, and RenderCharacter purity.
// Entry points: main (registered as character_pipeline_native_contract on Linux native CTest).
// Collaborators: ZzzCharacter.cpp, CharacterRender*.cpp, BoneManager, GIPetManager.
// Invariant: 5x consecutive RenderCharacter calls leave CHARACTER/OBJECT memory bit-identical and PRNG untouched.
#include "stdafx.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Character/CSParts.h"
#include "GameLogic/Pets/CSPetSystem.h"
#include "GameLogic/Pets/GIPetManager.h"
#include "Engine/Object/CharacterRenderPipeline.h"
#include "Engine/Object/CharacterHudRoster.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Models/ZzzBMD.h"

namespace
{
bool Failure(const char* check, int index = -1)
{
    std::fprintf(stderr, "character_pipeline_native_contract: %s at %d\n", check, index);
    return false;
}

bool VerifyRosterLifecycleAndOverflowTeardown()
{
    ReleaseCharacters();
    for (int slot = 0; slot < MAX_CHARACTERS_CLIENT; ++slot)
    {
        const int key = (slot < 360) ? (1000 + slot) : ((slot % 2 == 0) ? (70000 + slot) : (-40000 - slot));
        CHARACTER* created = CreateCharacter(key, MODEL_PLAYER, 20, 20, 0.f);
        if (created != &CharactersClient[slot] || !created->Object.Live || created->Key != key)
            return Failure("spawn or key", slot);
        if (FindCharacterIndex(key) != slot || FindCharacterByKey(key) != created)
            return Failure("key lookup", slot);
    }

    // Slot 400 overflow sentinel path: when 0..399 are full, CreateCharacter returns &CharactersClient[400].
    CHARACTER* overflow = CreateCharacter(999999, MODEL_PLAYER, 25, 25, 0.f);
    if (overflow != &CharactersClient[MAX_CHARACTERS_CLIENT])
        return Failure("overflow slot");
    if (FindCharacterIndex(999999) != MAX_CHARACTERS_CLIENT || FindCharacterByKey(999999) != nullptr)
        return Failure("overflow exclusion");

    // Attach heap resources to live slot, overflow sentinel, and CharacterView to verify 0-leak ReleaseCharacters().
    CharactersClient[0].m_pParts = static_cast<CSIPartsMDL*>(new CSParts(MODEL_XMAS_EVENT_EARRING, 20));
    CreateCharacterPointer(&CharacterView, MODEL_PLAYER, 10, 10, 0.f);
    if (CharacterView.Object.BoneTransform == nullptr || overflow->Object.BoneTransform == nullptr)
        return Failure("preview or overflow did not allocate bones");

    const auto epochBeforeRelease = Render::Effects::Step::mapGeneration;
    ReleaseCharacters();
    if (Render::Effects::Step::mapGeneration <= epochBeforeRelease)
        return Failure("map epoch not advanced");

    for (int slot = 0; slot <= MAX_CHARACTERS_CLIENT; ++slot)
    {
        if (CharactersClient[slot].Object.Live || CharactersClient[slot].Object.BoneTransform != nullptr ||
            CharactersClient[slot].m_pParts != nullptr || CharactersClient[slot].m_pTempParts != nullptr ||
            CharactersClient[slot].Object.m_pCloth != nullptr)
        {
            return Failure("unreleased slot", slot);
        }
    }

    if (CharacterView.Object.Live || CharacterView.Object.BoneTransform != nullptr)
        return Failure("unreleased preview");
    return FindCharacterIndex(1000) == MAX_CHARACTERS_CLIENT && FindCharacterIndex(70360) == MAX_CHARACTERS_CLIENT;
}

void BuildAnimatedRig(BMD& model)
{
    model.NumActions = 1;
    model.Actions = new Action_t[1]{};
    model.Actions[0].NumAnimationKeys = 2;
    model.NumBones = 1;
    model.Bones = new Bone_t[1]{};
    auto& root = model.Bones[0];
    root.Parent = -1;
    root.BoneMatrixes = new BoneMatrix_t[1]{};
    auto& track = root.BoneMatrixes[0];
    track.Position = new vec3_t[2]{};
    track.Rotation = new vec3_t[2]{};
    track.Quaternion = new vec4_t[2]{};
    track.Position[1][0] = 23.f;
    track.Quaternion[0][3] = 1.f;
    track.Quaternion[1][3] = 1.f;
}

bool VerifyVisualHudMembership()
{
    auto& hud = Engine::Characters::HudRoster<MAX_CHARACTERS_CLIENT>::Shared();
    auto* first = CreateCharacter(103, MODEL_PLAYER, 20, 21, 0.f);
    auto* second = CreateCharacter(205, MODEL_PLAYER, 20, 22, 0.f);
    hud.Observe(CharactersClient, false, [] {
        Engine::Characters::VisitCharacterVisualSlots([](CHARACTER&, int) {});
    });
    DeleteCharacter(first, &first->Object);
    auto* replacement = CreateCharacter(309, MODEL_PLAYER, 20, 23, 0.f);
    std::array<int, 2> seen{};
    size_t count = 0;
    hud.ForEach(CharactersClient, [](size_t i) { return CharactersClient[i].Object.Live; }, [&](size_t i) {
        if (count < seen.size())
            seen[count] = CharactersClient[i].Key;
        ++count;
    });
    return first == replacement && second == &CharactersClient[1] && count == 2 && seen[0] == 309 && seen[1] == 205;
}

bool VerifyLegacyDecorationAndDeletion()
{
    ReleaseCharacters();
    auto* first = CreateCharacter(317, MODEL_PLAYER, 1, 1, 0.f);
    auto* second = CreateCharacter(413, MODEL_PLAYER, 2, 2, 0.f);
    second->Key = 99991;  // The unopened legacy map decoration writes this after the spawn callback.
    if (FindCharacterByKey(99991) != second || FindCharacterByKey(413) != nullptr)
        return false;
    first->Object.Live = false;  // Editor/selection teardown can precede the next movement tick.
    auto* replacement = CreateCharacter(557, MODEL_PLAYER, 3, 3, 0.f);
    return first == replacement && FindCharacterByKey(317) == nullptr && FindCharacterByKey(557) == replacement;
}

class InspectedSpirit final : public CSPetDarkSpirit
{
public:
    using CSPetDarkSpirit::CSPetDarkSpirit;
    CHARACTER& Actor() { return m_PetCharacter; }
    const PET_INFO* Info() const { return m_pPetInfo; }
};

bool VerifyAttachedPetDraws()
{
    auto* owner = CreateCharacter(1245, MODEL_PLAYER, 16, 16, 0.f);
    BuildAnimatedRig(Models[MODEL_DARK_SPIRIT]);
    auto* pet = new InspectedSpirit(owner);
    owner->m_pPet = pet;
    auto& actor = pet->Actor();
    if (!actor.Object.BoneTransform || pet->Info() != owner->GetEquipedPetInfo(PET_TYPE_DARK_SPIRIT))
        return Failure("pet bound to wrong owner or missing animated rig");
    actor.Object.OBB.StartPos[0] = -107.f;
    actor.Object.BoneTransform[0][0][3] = -851.f;
    std::array<unsigned char, sizeof(CHARACTER)> saved{};
    std::memcpy(saved.data(), &actor, saved.size());
    for (int pass = 0; pass < 5; ++pass)
    {
        giPetManager::RenderPet(owner);
        // Exercise the real mesh path even when a headless camera culls the scene.
        Engine::Characters::DrawPetObject(actor, 0);
        if (std::memcmp(saved.data(), &actor, saved.size()) || actor.Object.BoneTransform[0][0][3] != -851.f)
            return Failure("pet draw changed simulation", pass);
    }
    return true;
}

bool VerifyRenderCharacterIdempotenceAndRngPurity()
{
    ReleaseCharacters();
    BuildAnimatedRig(Models[MODEL_PLAYER]);

    CHARACTER* c = CreateCharacter(77777, MODEL_PLAYER, 64, 64, 45.f);
    if (c != &CharactersClient[0])
        return false;

    c->HideShadow = true;
    c->Change = true;
    c->PK = PVP_MURDERER2;
    c->MonsterIndex = MONSTER_TERRIBLE_BUTCHER;
    c->Object.Visible = true;
    c->Object.Alpha = 0.85f;
    c->Object.BlendMesh = -1;
    c->Object.BlendMeshLight = 0.9f;
    Vector(0.25f, 0.35f, 0.45f, c->Light);

    WorldTime = 4800.0;
    MoveCharacterVisual(c, &c->Object);
    // Collision state belongs to simulation, including before the very first draw.
    c->Object.OBB.StartPos[0] = -123.5f;
    c->Object.BoneTransform[0][0][3] = -271.f;
    const auto boneBefore = c->Object.BoneTransform[0][0][3];

    alignas(CHARACTER) unsigned char baselineBytes[sizeof(CHARACTER)]{};
    std::memcpy(baselineBytes, c, sizeof(CHARACTER));

    std::srand(424242);
    std::array<int, 8> expectedRng{};
    for (int& sample : expectedRng)
        sample = std::rand();

    std::srand(424242);
    for (int pass = 0; pass < 5; ++pass)
    {
        RenderCharacter(c, &c->Object, 0);
        if (std::memcmp(baselineBytes, c, sizeof(CHARACTER)) != 0 ||
            c->Object.BoneTransform[0][0][3] != boneBefore)
            return false;
    }

    for (const int expected : expectedRng)
    {
        if (std::rand() != expected)
            return false;
    }

    ReleaseCharacters();
    return true;
}
}  // namespace

int main()
{
    Models = new BMD[MAX_MODELS]{};
    CharactersClient = new CHARACTER[MAX_CHARACTERS_CLIENT + 1]{};

    const bool poolOk = VerifyRosterLifecycleAndOverflowTeardown();
    const bool hudOk = poolOk && VerifyVisualHudMembership();
    const bool rosterOk = hudOk && VerifyLegacyDecorationAndDeletion();
    if (poolOk && !hudOk)
        Failure("HUD membership");
    if (hudOk && !rosterOk)
        Failure("direct decoration key or deletion");
    const bool purityOk = rosterOk && VerifyRenderCharacterIdempotenceAndRngPurity() && VerifyAttachedPetDraws();

    ReleaseCharacters();
    delete[] CharactersClient;
    CharactersClient = nullptr;
    delete[] Models;
    Models = nullptr;

    if (!rosterOk)
    {
        std::fprintf(stderr, "character_pipeline_native_contract: roster lifecycle or teardown check failed\n");
        return 1;
    }
    if (!purityOk)
    {
        std::fprintf(stderr, "character_pipeline_native_contract: RenderCharacter memcmp/PRNG purity check failed\n");
        return 1;
    }

    std::puts("character_pipeline_native_contract: indexed roster, overflow teardown, and draw purity OK");
    return 0;
}
