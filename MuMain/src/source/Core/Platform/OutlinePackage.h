#pragma once

#include <cstdint>
#include <span>

namespace Core::Text
{
enum class OutlineFile : unsigned
{
    CjkRegular,
    CjkBold,
    LatinRegular,
    LatinBold
};
// Read only immutable build resources / signed APK assets; never pass fonts from game Data to stb.
std::span<const std::uint8_t> OutlineBytes(OutlineFile file);
}
