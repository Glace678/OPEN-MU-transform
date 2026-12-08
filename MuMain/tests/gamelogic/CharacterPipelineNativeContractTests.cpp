// Purpose: Exercise real linked MuClient character roster lifecycle, overflow sentinel teardown, and RenderCharacter purity.
// Entry points: main (registered as character_pipeline_native_contract on Linux native CTest).
// Collaborators: ZzzCharacter.cpp, CharacterRosterLifecycle.cpp, CharacterRender*.cpp, BoneManager, GIPetManager.
// Invariant: 5x consecutive RenderCharacter calls leave CHARACTER/OBJECT memory bit-identical and PRNG untouched.
#include "stdafx.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Character/CSParts.h"
#include "Engine/Object/CharacterRenderPipeline.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Engine/Object/ZzzObject.h"
#include "Render/Effects/EffectStep.h"
#include "Render/Models/ZzzBMD.h"

namespace
{
bool VerifyRosterLifecycleAndOverflowTeardown()
{
    ReleaseCharacters();
    for (int slot = 0; slot < MAX_CHARACTERS_CLIENT; ++slot)
    {
        const int key = (slot < 360) ? (1000 + slot) : ((slot % 2 == 0) ? (70000 + slot) : (-40000 - slot));
        CHARACTER* created = CreateCharacter(key, MODEL_PLAYER, 20, 20, 0.f);
        if (created != &CharactersClient[slot] || !created->Object.Live || created->Key != key)
            return false;
        if (FindCharacterIndex(key) != slot || FindCharacterByKey(key) != created)
            return false;
    }

    // Slot 400 overflow sentinel path: when 0..399 are full, CreateCharacter returns &CharactersClient[400].
    CHARACTER* overflow = CreateCharacter(999999, MODEL_PLAYER, 25, 25, 0.f);
    if (overflow != &CharactersClient[MAX_CHARACTERS_CLIENT])
        return false;
    if (FindCharacterIndex(999999) != MAX_CHARACTERS_CLIENT || FindCharacterByKey(999999) != nullptr)
        return false;

    // Attach heap resources to live slot, overflow sentinel, and CharacterView to verify 0-leak ReleaseCharacters().
    CharactersClient[0].m_pParts = static_cast<CSIPartsMDL*>(new CSParts(MODEL_XMAS_EVENT_EARRING, 20));
    CreateCharacterPointer(&CharacterView, MODEL_PLAYER, 10, 10, 0.f);
    if (CharacterView.Object.BoneTransform == nullptr || overflow->Object.BoneTransform == nullptr)
        return false;

    const auto epochBeforeRelease = Render::Effects::Step::mapGeneration;
    ReleaseCharacters();
    if (Render::Effects::Step::mapGeneration <= epochBeforeRelease)
        return false;

    for (int slot = 0; slot <= MAX_CHARACTERS_CLIENT; ++slot)
    {
        if (CharactersClient[slot].Object.Live || CharactersClient[slot].Object.BoneTransform != nullptr ||
            CharactersClient[slot].m_pParts != nullptr || CharactersClient[slot].m_pTempParts != nullptr ||
            CharactersClient[slot].Object.m_pCloth != nullptr)
        {
            return false;
        }
    }

    if (CharacterView.Object.Live || CharacterView.Object.BoneTransform != nullptr)
        return false;
    return FindCharacterIndex(1000) == MAX_CHARACTERS_CLIENT && FindCharacterIndex(70360) == MAX_CHARACTERS_CLIENT;
}

bool VerifyRenderCharacterIdempotenceAndRngPurity()
{
    ReleaseCharacters();
    Models[MODEL_PLAYER].NumActions = 1;
    Models[MODEL_PLAYER].NumBones = 0;
    Models[MODEL_PLAYER].NumMeshs = 0;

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
    MoveCharacterVisuals(c, &c->Object);
    Calc_RenderObject(&c->Object, false, 0, 0);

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
        if (std::memcmp(baselineBytes, c, sizeof(CHARACTER)) != 0)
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

    const bool rosterOk = VerifyRosterLifecycleAndOverflowTeardown();
    const bool purityOk = rosterOk && VerifyRenderCharacterIdempotenceAndRngPurity();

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

    std::puts("character_pipeline_native_contract: O(1) roster, overflow teardown, and 5x RenderCharacter purity OK");
    return 0;
}
