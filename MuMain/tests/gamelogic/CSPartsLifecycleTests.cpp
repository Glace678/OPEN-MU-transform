// Headless doctest regression suite compiling the real MuMain/src/source/Character/CSParts.cpp
// against minimal stubs in csparts_stubs/ to verify EtcPart lifecycle synchronization,
// m_pTempParts preservation, unconditional DeleteParts reset, and array bounds guards.
#include "doctest.h"

#include "stdafx.h"
#include "Character/CSParts.h"

#include <array>
#include <cwchar>

namespace
{
struct ScopedCharacterFixture
{
    CHARACTER                    character{};
    std::array<vec34_t, MAX_BONES> bones{};

    ScopedCharacterFixture()
    {
        ResetCSPartsStubEnvironment();
        character.Object.Type          = MODEL_PLAYER;
        character.Object.BoneTransform = bones.data();
        Vector(10.f, 20.f, 30.f, character.Object.Position);
        Vector(0.f, 0.f, 0.f, character.Object.Angle);
    }

    ~ScopedCharacterFixture()
    {
        DeleteParts(&character);
    }
};

CSIPartsMDL* AttachTempEarring(CHARACTER& character)
{
    auto* tempPart         = new CSParts(MODEL_XMAS_EVENT_EARRING, 20);
    character.m_pTempParts = static_cast<CSIPartsMDL*>(tempPart);
    return tempPart;
}
}  // namespace

TEST_SUITE("CSPartsLifecycleAndBounds")
{
    TEST_CASE("CreatePartsFactory synchronizes EtcPart mark transitions and stays stable when unchanged")
    {
        ScopedCharacterFixture fixture;
        CHARACTER&             c = fixture.character;

        c.EtcPart = PARTS_ATTACK_TEAM_MARK;
        CreatePartsFactory(&c);
        REQUIRE(c.m_pParts != nullptr);
        auto* firstPart = static_cast<CSIPartsMDL*>(c.m_pParts);
        CHECK(firstPart->GetEtcPart() == PARTS_ATTACK_TEAM_MARK);
        CHECK(firstPart->GetObject()->SubType == 0);

        // Calling again with the same EtcPart must keep the existing allocation.
        CreatePartsFactory(&c);
        CHECK(c.m_pParts == firstPart);

        // Switching to Attack2 must replace m_pParts instead of keeping Attack1.
        c.EtcPart = PARTS_ATTACK_TEAM_MARK2;
        CreatePartsFactory(&c);
        REQUIRE(c.m_pParts != nullptr);
        auto* secondPart = static_cast<CSIPartsMDL*>(c.m_pParts);
        CHECK(secondPart->GetEtcPart() == PARTS_ATTACK_TEAM_MARK2);
        CHECK(secondPart->GetObject()->SubType == 1);

        // Switching to Defense must replace m_pParts with Defense subtype 6.
        c.EtcPart = PARTS_DEFENSE_TEAM_MARK;
        CreatePartsFactory(&c);
        REQUIRE(c.m_pParts != nullptr);
        auto* thirdPart = static_cast<CSIPartsMDL*>(c.m_pParts);
        CHECK(thirdPart->GetEtcPart() == PARTS_DEFENSE_TEAM_MARK);
        CHECK(thirdPart->GetObject()->SubType == 6);
    }

    TEST_CASE("CreatePartsFactory clears m_pParts on PARTS_NONE or unknown enum while preserving m_pTempParts")
    {
        ScopedCharacterFixture fixture;
        CHARACTER&             c        = fixture.character;
        CSIPartsMDL*           tempPart = AttachTempEarring(c);

        c.EtcPart = PARTS_ATTACK_TEAM_MARK3;
        CreatePartsFactory(&c);
        REQUIRE(c.m_pParts != nullptr);
        CHECK(c.m_pTempParts == tempPart);

        // ChaosCastle resets EtcPart to PARTS_NONE without calling DeleteParts.
        c.EtcPart = PARTS_NONE;
        CreatePartsFactory(&c);
        CHECK(c.m_pParts == nullptr);
        CHECK(c.m_pTempParts == tempPart);

        // Re-create a valid part, then transition to an unrecognized EtcPart value.
        c.EtcPart = PARTS_ATTACK_TEAM_MARK;
        CreatePartsFactory(&c);
        REQUIRE(c.m_pParts != nullptr);

        c.EtcPart = PARTS_LION;
        CreatePartsFactory(&c);
        CHECK(c.m_pParts == nullptr);
        CHECK(c.m_pTempParts == tempPart);
    }

    TEST_CASE("GM PARTS_WEBZEN assignment replaces m_pParts while preserving m_pTempParts")
    {
        ScopedCharacterFixture fixture;
        CHARACTER&             c        = fixture.character;
        CSIPartsMDL*           tempPart = AttachTempEarring(c);

        c.EtcPart = PARTS_ATTACK_TEAM_MARK;
        CreatePartsFactory(&c);
        REQUIRE(c.m_pParts != nullptr);

        c.Object.HasGmBuff = true;
        CreatePartsFactory(&c);
        REQUIRE(c.m_pParts != nullptr);
        auto* webzenPart = static_cast<CSIPartsMDL*>(c.m_pParts);
        CHECK(c.EtcPart == PARTS_WEBZEN);
        CHECK(webzenPart->GetEtcPart() == PARTS_WEBZEN);
        CHECK(webzenPart->GetObject()->Type == MODEL_WEBZEN_MARK);
        CHECK(c.m_pTempParts == tempPart);

        // Operator CtlCode also preserves m_pTempParts across repeated factory calls.
        c.Object.HasGmBuff = false;
        c.CtlCode          = CTLCODE_20OPERATOR;
        CreatePartsFactory(&c);
        CHECK(c.m_pParts == webzenPart);
        CHECK(c.m_pTempParts == tempPart);
    }

    TEST_CASE("DeleteParts resets managed EtcPart even when m_pParts is null and preserves Blood Castle 1..3")
    {
        ScopedCharacterFixture fixture;
        CHARACTER&             c = fixture.character;

        // Null pointer is a safe no-op.
        DeleteParts(nullptr);

        // Early buff removal before CreatePartsFactory instantiates m_pParts.
        c.EtcPart = PARTS_WEBZEN;
        CHECK(c.m_pParts == nullptr);
        AttachTempEarring(c);

        DeleteParts(&c);
        CHECK(c.EtcPart == 0);
        CHECK(c.m_pParts == nullptr);
        CHECK(c.m_pTempParts == nullptr);

        // Blood Castle quest-item markers (1..3) have no m_pParts allocation and must survive DeleteParts.
        for (BYTE bcEtcPart = 1; bcEtcPart <= 3; ++bcEtcPart)
        {
            c.EtcPart = bcEtcPart;
            CHECK(c.m_pParts == nullptr);
            DeleteParts(&c);
            CHECK(c.EtcPart == bcEtcPart);
        }
    }

    TEST_CASE("CSParts2D::IStep guards out-of-range GuildMarkIndex and applies union-master offsets")
    {
        ScopedCharacterFixture fixture;
        CHARACTER&             c     = fixture.character;
        auto&                  state = GetCSPartsStubState();

        c.EtcPart     = PARTS_ATTACK_TEAM_MARK2;  // base SubType == 1
        c.GuildStatus = G_MASTER;
        CreatePartsFactory(&c);
        REQUIRE(c.m_pParts != nullptr);

        // Out-of-range GuildMarkIndex (-1 and MAX_MARKS) must not read GuildMark OOB.
        c.GuildMarkIndex = -1;
        StepParts(&c);
        CHECK(state.createSpriteCalls == 1);
        CHECK(state.lastSpriteType == BITMAP_FORMATION_MARK);
        CHECK(state.lastSpriteSubType == 1);

        c.GuildMarkIndex = static_cast<short>(MAX_MARKS);
        StepParts(&c);
        CHECK(state.createSpriteCalls == 2);
        CHECK(state.lastSpriteSubType == 1);

        // Valid union master with UnionName == GuildName gets +3 for attack marks.
        c.GuildMarkIndex = 7;
        std::wcsncpy(GuildMark[7].GuildName, L"Alpha", 15);
        std::wcsncpy(GuildMark[7].UnionName, L"Alpha", 15);
        StepParts(&c);
        CHECK(state.createSpriteCalls == 3);
        CHECK(state.lastSpriteSubType == 4);

        // Valid union master with empty UnionName gets +1 for defense mark (base 6 -> 7).
        c.EtcPart = PARTS_DEFENSE_TEAM_MARK;
        CreatePartsFactory(&c);
        std::wcsncpy(GuildMark[7].UnionName, L"", 15);
        StepParts(&c);
        CHECK(state.createSpriteCalls == 4);
        CHECK(state.lastSpriteSubType == 7);

        // Non-union-master guild (different union name) keeps base SubType 6.
        std::wcsncpy(GuildMark[7].UnionName, L"OtherUnion", 15);
        StepParts(&c);
        CHECK(state.createSpriteCalls == 5);
        CHECK(state.lastSpriteSubType == 6);
    }

    TEST_CASE("Step and render methods guard out-of-range model, bone, and null Models pointers")
    {
        ScopedCharacterFixture fixture;
        CHARACTER&             c     = fixture.character;
        auto&                  state = GetCSPartsStubState();

        // Valid CSParts baseline executes transform, animation, and render.
        CSParts validPart(MODEL_WEBZEN_MARK, 20);
        validPart.IStep(&c);
        validPart.IRender(&c);
        CHECK(state.transformCalls == 2);
        CHECK(state.playAnimationCalls == 1);
        CHECK(state.renderObjectCalls == 1);

        // Invalid character model index (-1 and MAX_MODELS) skips all model/bone access.
        ResetCSPartsStubEnvironment();
        c.Object.Type = -1;
        validPart.IStep(&c);
        validPart.IRender(&c);
        c.Object.Type = MAX_MODELS;
        validPart.IStep(&c);
        validPart.IRender(&c);
        CHECK(state.transformCalls == 0);
        CHECK(state.playAnimationCalls == 0);
        CHECK(state.renderObjectCalls == 0);

        // Invalid part model index on CSParts and CSAnimationParts.
        c.Object.Type = MODEL_PLAYER;
        CSParts          badModelPart(MAX_MODELS, 20);
        CSAnimationParts badAnimPart(-1, 20);
        badModelPart.IStep(&c);
        badModelPart.IRender(&c);
        badAnimPart.Animation(&c);
        badAnimPart.IStep(&c);
        badAnimPart.IRender(&c);
        CHECK(state.transformCalls == 0);
        CHECK(state.playAnimationCalls == 0);
        CHECK(state.renderObjectCalls == 0);

        // Invalid bone indices (-1 and MAX_BONES) on CSParts, CSAnimationParts, and CSParts2D.
        CSParts          badBoneLow(MODEL_WEBZEN_MARK, -1);
        CSParts          badBoneHigh(MODEL_WEBZEN_MARK, MAX_BONES);
        CSAnimationParts badAnimBone(MODEL_WEBZEN_MARK, MAX_BONES);
        CSParts2D        bad2DBone(BITMAP_FORMATION_MARK, 0, MAX_BONES);
        badBoneLow.IStep(&c);
        badBoneLow.IRender(&c);
        badBoneHigh.IStep(&c);
        badBoneHigh.IRender(&c);
        badAnimBone.IStep(&c);
        badAnimBone.IRender(&c);
        bad2DBone.IStep(&c);
        CHECK(state.transformCalls == 0);
        CHECK(state.playAnimationCalls == 0);
        CHECK(state.renderObjectCalls == 0);
        CHECK(state.createSpriteCalls == 0);

        // CSParts2D with invalid character o->Type skips transform and sprite creation.
        CSParts2D valid2D(BITMAP_FORMATION_MARK, 0, 20);
        c.Object.Type = MAX_MODELS;
        valid2D.IStep(&c);
        CHECK(state.transformCalls == 0);
        CHECK(state.createSpriteCalls == 0);

        // Null Models pointer safely returns early.
        c.Object.Type = MODEL_PLAYER;
        Models        = nullptr;
        validPart.IStep(&c);
        validPart.IRender(&c);
        valid2D.IStep(&c);
        CHECK(state.transformCalls == 0);
        CHECK(state.renderObjectCalls == 0);
        CHECK(state.createSpriteCalls == 0);
    }
}
