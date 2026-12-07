// Purpose: simulate Raklion's signal-fire emitters on the fixed 25 Hz reference clock.
// Entry points: CGM_Raklion::StepAmbientObject.
// Collaborators: Raklion prop registration and MapVisualTicks; animated ice statues
//   (types 16, 17, 19, 20, 21) are stepped once per tick by TickExpansionProp.
// Invariant: each prop advances at most once per simulation tick, never on draw.
#include "stdafx.h"

#include "World/GameMaps/GM_Raklion.h"
#include "Render/Effects/ZzzEffect.h"
#include <bit>

namespace SEASON4A
{
namespace
{
bool IsSignalFire(short type) noexcept
{
    return type == 70 || type == 80;
}

void EmitSignalFire(OBJECT& object, std::minstd_rand& random)
{
    vec3_t light{};
    if (object.Type == 70)
    {
        Vector(0.1f, 0.4f, 1.0f, light);
    }
    else
    {
        Vector(0.7f, 0.2f, 0.1f, light);
    }

    constexpr int textures[]{BITMAP_FIRE_HIK1_MONO, BITMAP_FIRE_HIK2_MONO, BITMAP_FIRE_HIK3_MONO};
    const auto variant = random() % std::size(textures);
    CreateParticle(textures[variant], object.Position, object.Angle, light, variant == 1 ? 6 : 2, object.Scale);
    CreateParticle(BITMAP_FIRE_HIK1_MONO, object.Position, object.Angle, light, 2, object.Scale);
}
}

void CGM_Raklion::StepAmbientObject(OBJECT& object)
{
    if (!IsSignalFire(object.Type))
        return;

    auto [position, inserted] = m_ambientObjects.try_emplace(&object);
    auto& state = position->second;
    if (inserted)
    {
        const auto x = std::bit_cast<std::uint32_t>(object.Position[0]);
        const auto y = std::bit_cast<std::uint32_t>(object.Position[1]);
        state.random.seed(x ^ std::rotl(y, 9) ^ static_cast<std::uint32_t>(object.Type));
    }
    const int ticks = state.clock.Consume(WorldTime);
    for (int i = 0; i < ticks; ++i)
    {
        EmitSignalFire(object, state.random);
    }
}
}
