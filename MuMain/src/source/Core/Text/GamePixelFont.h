#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace mu::pixel
{
enum class Region
{
    Common,
    Japanese,
    Traditional,
    Korean
};
struct Glyph
{
    const std::uint8_t* rows{};
    int                 width{}, back{};
    bool                mark{};
};
struct Surface
{
    std::uint8_t* data{};  // BGR24 at logical row zero; bottom-up DIBs use negative stride
    int           width{}, height{}, stride{};
};
using Color = std::array<std::uint8_t, 3>;
class Atlas
{
public:
    // Bytes must outlive this object. No native structs, aligned reads or system faces.
    bool  open(std::span<const std::uint8_t> bytes);
    bool  valid() const { return pool != nullptr; }
    Glyph find(std::uint32_t scalar, Region region) const;
    bool  contains(std::uint32_t scalar, Region region) const;

private:
    const std::uint8_t* directories[3]{};
    std::size_t         counts[3]{};
    const std::uint8_t* pool{};
    Glyph               lookup(std::uint32_t scalar, unsigned table) const;
};
// Patch only the numeric cells in the original damage/HUD sprite strip; keep the adjacent MISS art.
void ApplyDigitStrip(const Atlas&, std::span<std::uint8_t> rgba, int width, int height);
int  Measure(const Atlas&, Region, std::wstring_view text, int height);
void Paint(const Atlas&, Region, std::wstring_view text, int height, bool bold, Surface target, int x, int y, Color ink,
           Color paper);

namespace detail
{
inline constexpr std::size_t kRasterCacheSets = 128;
inline constexpr std::size_t kRasterCacheWays = 4;
std::size_t                  RasterCacheSet(const std::uint8_t* rows, int widthPx, int heightPx, bool bold) noexcept;
}  // namespace detail
}  // namespace mu::pixel
