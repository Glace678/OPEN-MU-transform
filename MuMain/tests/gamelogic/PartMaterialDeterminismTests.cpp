// Purpose: exercise production equipment material dispatch at multiple refresh rates.
// Entry points: CheckClock and CompareModel.
// Collaborators: Real material families, real model IDs and a recording BMD.
// Invariant: Every channel and emitted layer must match, not just the final UV.

#include "doctest.h"
#include "Engine/Object/PartMaterialClient.h"
#include "Engine/Object/PartMaterialClock.h"
#include "Engine/Object/PartMaterialPasses.h"
#include "Engine/Object/WorldObjectCostumeClock.h"
#include "MaterialCatalogCases.h"
#include <array>
#include <stdexcept>

namespace
{
using Trace = std::vector<DrawCommand>;

void DrawOne(BMD& model, OBJECT& o, int type)
{
    const auto initial = std::to_array(model.BodyLight);
    commands.clear();
    RenderPartObjectBody(&model, &o, type, 0.85f, RENDER_TEXTURE);
    if (initial != std::to_array(model.BodyLight))
        throw std::runtime_error("base material changed BodyLight");
    RenderPartObjectBodyColor(&model, &o, type, 0.8f, RENDER_CHROME | RENDER_BRIGHT, 0.7f, BITMAP_CHROME, 0);
    if (initial != std::to_array(model.BodyLight))
        throw std::runtime_error("primary tint changed BodyLight");
    RenderPartObjectBodyColor2(&model, &o, type, 0.7f, RENDER_CHROME, 0.3f, BITMAP_CHROME);
    if (initial != std::to_array(model.BodyLight))
        throw std::runtime_error("body light escaped a material pass");
}

void Compare(const Trace& expected, const Trace& actual)
{
    if (expected.size() != actual.size())
        throw std::runtime_error("material draw count changed");
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        const auto& a = expected[i];
        const auto& b = actual[i];
        if (a.mesh != b.mesh || a.flags != b.flags || a.blend != b.blend || a.hidden != b.hidden
            || a.texture != b.texture || a.stream != b.stream)
            throw std::runtime_error("material draw order or flags changed");
        for (std::size_t k = 0; k < a.values.size(); ++k)
            if (!(std::abs(a.values[k] - b.values[k]) < 1e-5f))
                throw std::runtime_error("material UV, alpha or light diverged");
    }
}

void CompareModel(int type, int crowd, int hz, int costume = 0)
{
    CAPTURE(type);
    CAPTURE(hz);
    CAPTURE(costume);
    std::array<OBJECT, 25> actors{};
    for (auto& actor : actors)
    {
        actor.Type = costume ? MODEL_PLAYER : type;
        actor.Kind = costume ? KIND_PLAYER : 0;
        actor.SubType = costume;
    }
    BMD& model = Models[actors.front().Type];
    std::vector<Trace> reference;
    for (int tick = 0; tick <= 100; ++tick)
    {
        WorldTime = tick * 40.0;
        DrawOne(model, actors[0], type);
        reference.push_back(commands);
    }
    int displayed = 0;
    for (int tick = 0; tick <= 100; ++tick)
    {
        const double aligned = tick * 40.0;
        while (1000.0 * displayed / hz < aligned)
        {
            WorldTime = 1000.0 * displayed++ / hz;
            DrawOne(model, actors[0], type);
        }
        WorldTime = aligned;
        for (int i = 0; i < crowd; ++i)
        {
            DrawOne(model, actors[i], type);
            Compare(reference[tick], commands);
        }
    }
}

void CheckClock(int hz)
{
    for (const int type : materialCatalog)
        CompareModel(type, 25, hz);
    for (int costume : {MODEL_CURSEDTEMPLE_ALLIED_PLAYER, MODEL_CURSEDTEMPLE_ILLUSION_PLAYER, MODEL_HALLOWEEN,
                        MODEL_XMAS_EVENT_CHANGE_GIRL, MODEL_PANDA, MODEL_GM_CHARACTER})
        CompareModel(MODEL_PLAYER, 25, hz, costume);
}
}

TEST_CASE("material - all authored equipment recipes have stable multi-actor clocks")
{
    for (const int hz : {25, 30, 60, 144, 240})
        CheckClock(hz);
}

TEST_CASE("material - Storm atlas and Kundun triangle obey their authored keyframes")
{
    for (int tick = 0; tick <= 100; ++tick)
    {
        CHECK(PartMaterial::StormAtlasU(tick * 40.0) == ((tick % 16) / 4) * 0.25f);
        const float light = tick <= 50 ? (50 + tick) * 0.01f : (150 - tick) * 0.01f;
        CHECK(PartMaterial::SymbolLight(tick * 40.0) == doctest::Approx(light));
    }
}

TEST_CASE("material - shared wing descriptor preserves both authored layer orders")
{
    BMD model;
    OBJECT actor;
    const auto original = std::to_array(model.BodyLight);
    for (const int type : {MODEL_WINGS_OF_DESPAIR, MODEL_WING_OF_DIMENSION})
    {
        actor.Type = type;
        commands.clear();
        RenderPartObjectBody(&model, &actor, type, actor.Alpha, RENDER_TEXTURE);
        REQUIRE(commands.size() == 2);
        CHECK(commands[0].mesh == -1);
        CHECK(commands[0].flags == RENDER_TEXTURE);
        CHECK(commands[1].mesh == 1);
        const int authored = type == MODEL_WINGS_OF_DESPAIR ? RENDER_TEXTURE | RENDER_BRIGHT | RENDER_CHROME6
                                                              : RENDER_BRIGHT | RENDER_CHROME;
        CHECK(commands[1].flags == authored);
        CHECK(commands[1].texture == -1);
        CHECK(commands[1].values[2] == actor.BlendMeshTexCoordU);
        CHECK(commands[1].values[3] == actor.BlendMeshTexCoordV);
        CHECK(std::to_array(model.BodyLight) == original);
    }
}

TEST_CASE("material - costume frame transitions retain per-actor identity without cross-slot leakage")
{
    WorldObject::FrameCursor first, second;
    CHECK(first.Observe(11, 4, 18, 3, 1, 7) == 18);
    CHECK(second.Observe(72, 4, 21, 3, 1, 7) == 21);
    CHECK(first.Observe(11, 4, 19, 3, 1, 7) == 18);
    CHECK(first.Observe(11, 4, 19, 3, 1, 7) == 19);
    CHECK(second.Observe(72, 4, 22, 3, 1, 7) == 21);
    CHECK(second.Observe(32, 4, 8, 3, 1, 7) == 8);
    CHECK(first.Observe(11, 4, 20, 3, 1, 8) == 20);
    first.Reset();
    CHECK(first.Observe(11, 4, 6, 3, 1, 8) == 6);
}

TEST_CASE("material - Phoenix Soul Star and Sword 35 Wing do not emit duplicate mesh 0 base texture")
{
    BMD        model;
    OBJECT     actor;
    const auto original = std::to_array(model.BodyLight);
    for (const int type : {static_cast<int>(MODEL_PHOENIX_SOUL_STAR), static_cast<int>(MODEL_SWORD_35_WING)})
    {
        CAPTURE(type);
        actor.Type = type;
        commands.clear();
        RenderPartObjectBody(&model, &actor, type, actor.Alpha, RENDER_TEXTURE);
        REQUIRE(commands.size() == 4);
        CHECK(commands[0].mesh == -1);
        CHECK(commands[0].flags == RENDER_TEXTURE);
        CHECK(commands[1].mesh == 0);
        CHECK(commands[1].flags == RENDER_BRIGHT);
        CHECK(commands[2].mesh == 1);
        CHECK(commands[3].mesh == 1);
        CHECK(std::to_array(model.BodyLight) == original);
    }
}

TEST_CASE("material - Illusion cloth allocates one instance and costume draw does not allocate cloth")
{
    OBJECT illusion{};
    PartMaterial::PrepareIllusionCloth(&illusion);
    REQUIRE(illusion.m_pCloth != nullptr);
    CHECK(illusion.m_byNumCloth == 1);
    delete[] static_cast<CPhysicsCloth*>(illusion.m_pCloth);
    illusion.m_pCloth     = nullptr;
    illusion.m_byNumCloth = 0;

    BMD model;
    for (const int costume : {MODEL_CURSEDTEMPLE_ALLIED_PLAYER, MODEL_CURSEDTEMPLE_ILLUSION_PLAYER, MODEL_HALLOWEEN,
                              MODEL_GM_CHARACTER})
    {
        OBJECT actor{};
        actor.Type    = MODEL_PLAYER;
        actor.Kind    = KIND_PLAYER;
        actor.SubType = costume;
        commands.clear();
        RenderPartObjectBody(&model, &actor, MODEL_PLAYER, 1.0f, RENDER_TEXTURE);
        CHECK(actor.m_pCloth == nullptr);
        CHECK(actor.m_byNumCloth == 0);
    }
}
