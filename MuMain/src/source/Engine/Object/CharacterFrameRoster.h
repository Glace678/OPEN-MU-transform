#pragma once

// Main-thread scratch shared by movement, pose scheduling and ordered rendering.
// Slots, never CHARACTER pointers, live in the compact array. Rebuilds can happen in a visitor
// (spawn/reuse); resume after the slot just visited, exactly like the original increasing slot loop.
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include "Engine/Object/CharacterHudRoster.h"

namespace Engine::Characters
{
struct FrameEntry
{
    int slot{};
    float x{}, y{};
    float cameraDistanceSquared{};
    bool visible{};
    bool sampledFrustum{};
};

template <class Object>
bool CaptureLiveEntry(FrameEntry& entry, const Object& object, const float (&camera)[3])
{
    if (!object.Live)
        return false;
    entry.x = object.Position[0];
    entry.y = object.Position[1];
    const float dx = entry.x - camera[0];
    const float dy = entry.y - camera[1];
    const float dz = object.Position[2] - camera[2];
    entry.cameraDistanceSquared = dx * dx + dy * dy + dz * dz;
    entry.visible = object.Visible;
    return true;
}

template <std::size_t Capacity>
class FrameRoster
{
public:
    void Invalidate()
    {
        m_dirty = true;
        ++m_revision;
        if (m_hud)
            m_hud->Invalidate();
    }

    template <class Capture>
    void Ensure(Capture&& capture)
    {
        auto& hud = HudRoster<Capacity>::Shared();
        if (hud.Recording() && m_hud != &hud)
        {
            m_hud = &hud;
            m_dirty = true;
        }
        if (!m_dirty)
            return;
        m_size = 0;
        for (std::size_t index = 0; index < Capacity; ++index)
        {
            FrameEntry entry{};
            entry.slot = static_cast<int>(index);
            if (capture(entry))
                m_entries[m_size++] = entry;
        }
        m_dirty = false;
        if (m_hud && m_hud->Recording())
            m_hud->Publish(Entries());
    }

    template <class Capture, class Visit>
    void ForEach(Capture&& capture, Visit&& visit)
    {
        Ensure(capture);
        std::size_t cursor = 0;
        while (cursor < m_size)
        {
            auto& entry = m_entries[cursor++];
            const int lastSlot = entry.slot;
            const auto revision = m_revision;
            visit(entry);
            if (revision == m_revision)
                continue;
            Ensure(capture);
            const auto entries = Entries();
            const auto later = std::upper_bound(entries.begin(), entries.end(), lastSlot,
                [](int slot, const FrameEntry& candidate) { return slot < candidate.slot; });
            cursor = static_cast<std::size_t>(later - entries.begin());
        }
    }

    std::span<const FrameEntry> Entries() const { return {m_entries.data(), m_size}; }

private:
    HudRoster<Capacity>* m_hud{};
    std::array<FrameEntry, Capacity> m_entries{};
    std::size_t m_size{};
    std::size_t m_revision{};
    bool m_dirty{true};
};
}
