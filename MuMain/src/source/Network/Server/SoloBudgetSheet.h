#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace Network::SoloSheet
{
using Bytes = std::span<const std::uint8_t>;
inline std::uint16_t U16(Bytes b, std::size_t i)
{
    return static_cast<std::uint16_t>(b[i] | (static_cast<unsigned>(b[i + 1]) << 8));
}
inline std::uint32_t U32(Bytes b, std::size_t i)
{
    return static_cast<std::uint32_t>(U16(b, i)) | (static_cast<std::uint32_t>(U16(b, i + 2)) << 16);
}
inline bool Header(Bytes b, int kind)
{
    return b.size() >= 12 && b[0] == 0xC2 && b[3] == 0xFA && b[4] == kind && b[5] == 1 &&
           ((static_cast<std::size_t>(b[1]) << 8) | b[2]) == b.size();
}
struct Requirements { int level{}, strength{}, agility{}, vitality{}, energy{}, command{}; };
struct Skill { int damage{}, mana{}, ag{}; Requirements need{}; int delayMs{}; };

class HeroSheet
{
public:
    void Reset() { values.reset(); }
    [[nodiscard]] bool Receive(Bytes data)
    {
        if (!Header(data, 4) || data.size() != 72 || U16(data,6) != 1 || U16(data,8) || U16(data,10) != 1) return false;
        std::array<int,15> next{};
        for (unsigned i=0; i<next.size(); ++i)
        {
            const auto val = U32(data,12+4*i);
            if (val > 0x7fffffffu) return false;
            next[i] = static_cast<int>(val);
        }
        values = next; return true;
    }
    [[nodiscard]] bool Active() const { return values.has_value(); }
    [[nodiscard]] int Resolve(unsigned field, int legacy) const { return values && field < values->size() ? (*values)[field] : legacy; }
private:
    std::optional<std::array<int,15>> values{};
};
inline HeroSheet& HeroStats() { static HeroSheet value; return value; }

class SkillSheet
{
public:
    static constexpr int Limit = 650;
    void Reset() { active = {}; Abort(); }
    [[nodiscard]] const Skill* Find(int id) const
    {
        if (id < 0 || id >= Limit || !active[id]) return nullptr;
        return &*active[id];
    }
    [[nodiscard]] bool Receive(Bytes data)
    {
        if (!Header(data, 2)) return Abort();
        const auto total = U16(data, 6), offset = U16(data, 8), count = U16(data, 10);
        if (count > 32 || total > Limit || offset > total || count > total - offset ||
            (!count && total) || data.size() != 12u + 24u * count) return Abort();
        if (offset == 0) { staging = {}; expectedTotal = total; received = 0; lastId = -1; }
        if (expectedTotal != total || received != offset) return Abort();
        for (unsigned n = 0; n < count; ++n)
        {
            const auto i = 12u + 24u * n;
            const int id = U16(data, i);
            const auto delay = U32(data, i + 20);
            if (id <= lastId || id >= Limit || delay > 0x7fffffffu) return Abort();
            staging[id] = Skill{U16(data,i+2), U16(data,i+4), U16(data,i+6),
                                {U16(data,i+8), U16(data,i+10), U16(data,i+12), U16(data,i+14),
                                 U16(data,i+16), U16(data,i+18)}, static_cast<int>(delay)};
            lastId = id;
        }
        received += count;
        if (received == total) { active.swap(staging); Abort(); }
        return true;
    }
private:
    bool Abort() { expectedTotal = -1; received = 0; lastId = -1; return false; }
    std::array<std::optional<Skill>, Limit> active{}, staging{};
    int expectedTotal = -1, received = 0, lastId = -1;
};
inline SkillSheet& Skills() { static SkillSheet value; return value; }
inline int Delay(int id, int legacy) { const auto* s = Skills().Find(id); return s ? s->delayMs : legacy; }
}
