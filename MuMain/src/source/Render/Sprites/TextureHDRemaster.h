#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mu::hd
{
// Input and output are complete wrapped OZJ/OZT bytes, never loose JPG/TGA.
// Preserve encoded aspect and renderer POT padding ratios. When already at the
// device budget, copies the input without lossy recompression.
bool RemasterTexture(std::span<const std::uint8_t> input, std::string_view relative, int scale, int maxSize,
                     std::vector<std::uint8_t>& out, std::string& error);

// Source-aware restoration for remastered renditions (including cache hits).
// Use the original wrapped OZJ to recover an exact pure-black mask for every
// HD sample with exclusively exact-black source taps, even if its JPEG has
// non-neutral ringing. Does not change authored nonzero dark/contour pixels.
bool RestoreAdditiveBlackFromSource(std::span<const std::uint8_t> sourceOZJ, std::span<std::uint8_t> hdRgb,
                                   int width, int height) noexcept;

// Fallback for known additive HD renditions when original wrapped bytes are
// unavailable. Clears only neutral dark pixels connected to true-black seeds.
void CleanAdditiveBlack(std::span<std::uint8_t> rgb, int width, int height) noexcept;
}
