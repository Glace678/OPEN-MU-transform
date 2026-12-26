// Purpose: verify defensive bounds guards in WriteJpeg, SaveImage, and OpenJpegBuffer.
// Entry points: doctest TEST_CASE suites below.
// Collaborators: ZzzTexture.cpp, libturbojpeg (via MuHDCore), and platform path shims.
// Invariant: malformed inputs fail cleanly without std::bad_alloc or out-of-bounds access.
#include "stdafx.h"
#include "Render/Textures/ZzzTexture.h"

#include <array>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <doctest.h>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

CErrorReport g_ErrorReport;
HWND         g_hWnd = nullptr;

int MessageBoxW(HWND, const wchar_t*, const wchar_t*, UINT)
{
    return IDOK;
}

LRESULT SendMessage(HWND, UINT, WPARAM, LPARAM)
{
    return 0;
}

CBitmapCache::CBitmapCache()  = default;
CBitmapCache::~CBitmapCache() = default;
CGlobalBitmap::CGlobalBitmap()  = default;
CGlobalBitmap::~CGlobalBitmap() = default;

namespace
{
constexpr long   kOzjHeaderBytes       = 24L;
constexpr long   kOversizedFileBytes   = 64L * 1024L * 1024L + 1L;
constexpr int    kSmallImageDimension  = 8;
constexpr int    kRgbChannels          = 3;
constexpr int    kJpegQuality          = 90;

struct ScopedTempWorkDir
{
    std::filesystem::path previousCwd;
    std::filesystem::path root;

    ScopedTempWorkDir()
    {
        previousCwd = std::filesystem::current_path();
        auto tmpl   = (std::filesystem::temp_directory_path() / "mu-zzz-texture-bounds-XXXXXX").string();
        if (!mkdtemp(tmpl.data()))
        {
            throw std::system_error(errno, std::generic_category(), "mkdtemp");
        }
        root = std::filesystem::path(tmpl);
        std::filesystem::create_directories(root / "Data");
        std::filesystem::create_directories(root / "Data2");
        std::filesystem::current_path(root);
    }

    ~ScopedTempWorkDir()
    {
        std::error_code ignored;
        std::filesystem::current_path(previousCwd, ignored);
        std::filesystem::remove_all(root, ignored);
    }
};

void WriteBytes(const std::filesystem::path& path, const std::vector<unsigned char>& bytes)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    REQUIRE(out.good());
    if (!bytes.empty())
    {
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    REQUIRE(out.good());
}

void WriteSparseFile(const std::filesystem::path& path, std::uintmax_t byteSize)
{
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        REQUIRE(out.good());
    }
    std::filesystem::resize_file(path, byteSize);
}

std::vector<unsigned char> ReadBytes(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in.good());
    return std::vector<unsigned char>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
}  // namespace

TEST_CASE("zzz_texture_write_jpeg_bounds")
{
    ScopedTempWorkDir workDir;

    std::vector<unsigned char> rgb(static_cast<size_t>(kSmallImageDimension * kSmallImageDimension * kRgbChannels),
                                   0x7Fu);
    std::wstring               outPath  = (workDir.root / "rejected.jpg").wstring();
    std::wstring               emptyStr = L"";

    CHECK_FALSE(WriteJpeg(nullptr, kSmallImageDimension, kSmallImageDimension, rgb.data(), kJpegQuality));
    CHECK_FALSE(WriteJpeg(emptyStr.data(), kSmallImageDimension, kSmallImageDimension, rgb.data(), kJpegQuality));
    CHECK_FALSE(WriteJpeg(outPath.data(), kSmallImageDimension, kSmallImageDimension, nullptr, kJpegQuality));
    CHECK_FALSE(WriteJpeg(outPath.data(), 0, kSmallImageDimension, rgb.data(), kJpegQuality));
    CHECK_FALSE(WriteJpeg(outPath.data(), kSmallImageDimension, 0, rgb.data(), kJpegQuality));
    CHECK_FALSE(WriteJpeg(outPath.data(), -4, kSmallImageDimension, rgb.data(), kJpegQuality));
    CHECK_FALSE(WriteJpeg(outPath.data(), kSmallImageDimension, -4, rgb.data(), kJpegQuality));
    CHECK_FALSE(WriteJpeg(outPath.data(), INT_MAX, INT_MAX, rgb.data(), kJpegQuality));
    CHECK_FALSE(std::filesystem::exists(workDir.root / "rejected.jpg"));

    std::wstring validPath = (workDir.root / "valid.jpg").wstring();
    REQUIRE(WriteJpeg(validPath.data(), kSmallImageDimension, kSmallImageDimension, rgb.data(), kJpegQuality));
    const auto written = ReadBytes(workDir.root / "valid.jpg");
    REQUIRE(written.size() > 2);
    CHECK(written[0] == 0xFFu);
    CHECK(written[1] == 0xD8u);
}

TEST_CASE("zzz_texture_save_image_bounds")
{
    ScopedTempWorkDir workDir;

    std::vector<unsigned char> payload = {1, 2, 3, 4, 5, 6, 7, 8};
    std::wstring               ext     = L"ozj";
    std::wstring               negName = L"neg_header.jpg";

    SaveImage(-1, ext.data(), negName.data(), payload.data(), static_cast<int>(payload.size()));
    CHECK_FALSE(std::filesystem::exists(workDir.root / "Data" / "neg_header.ozj"));

    std::wstring hugeName = L"oversized.jpg";
    WriteSparseFile(workDir.root / "Data2" / "oversized.jpg", static_cast<std::uintmax_t>(kOversizedFileBytes));
    SaveImage(4, ext.data(), hugeName.data(), nullptr, 0);
    CHECK_FALSE(std::filesystem::exists(workDir.root / "Data" / "oversized.ozj"));

    std::wstring okName = L"valid.jpg";
    SaveImage(4, ext.data(), okName.data(), payload.data(), static_cast<int>(payload.size()));
    REQUIRE(std::filesystem::exists(workDir.root / "Data" / "valid.ozj"));
    const auto saved = ReadBytes(workDir.root / "Data" / "valid.ozj");
    CHECK(saved.size() == payload.size() + 4);
}

TEST_CASE("zzz_texture_open_jpeg_buffer_bounds")
{
    ScopedTempWorkDir workDir;

    std::vector<float> terrainLight(static_cast<size_t>(TERRAIN_SIZE * TERRAIN_SIZE * kRgbChannels), -1.0f);
    std::wstring       validName = L"TerrainLight.jpg";

    CHECK_FALSE(OpenJpegBuffer(nullptr, terrainLight.data()));
    CHECK_FALSE(OpenJpegBuffer(validName.data(), nullptr));

    // Exact 24-byte OZJ (0-byte JPEG payload) must fail cleanly.
    std::wstring exactHeaderName = L"ExactHeader.jpg";
    WriteBytes(workDir.root / "Data" / "ExactHeader.OZJ",
               std::vector<unsigned char>(static_cast<size_t>(kOzjHeaderBytes), 0xAAu));
    CHECK_FALSE(OpenJpegBuffer(exactHeaderName.data(), terrainLight.data()));

    // Oversized >64 MiB OZJ must fail before allocating jpegBuf.
    std::wstring hugeOzjName = L"OversizedTerrain.jpg";
    WriteSparseFile(workDir.root / "Data" / "OversizedTerrain.OZJ", static_cast<std::uintmax_t>(kOversizedFileBytes));
    CHECK_FALSE(OpenJpegBuffer(hugeOzjName.data(), terrainLight.data()));

    // Valid TERRAIN_SIZE x TERRAIN_SIZE OZJ round-trip.
    std::vector<unsigned char> terrainRgb(static_cast<size_t>(TERRAIN_SIZE * TERRAIN_SIZE * kRgbChannels), 0x80u);
    std::wstring               rawJpgPath = (workDir.root / "terrain_raw.jpg").wstring();
    REQUIRE(WriteJpeg(rawJpgPath.data(), TERRAIN_SIZE, TERRAIN_SIZE, terrainRgb.data(), 100));

    const auto                 jpgBytes = ReadBytes(workDir.root / "terrain_raw.jpg");
    std::vector<unsigned char> ozjBytes(static_cast<size_t>(kOzjHeaderBytes), 0x00u);
    ozjBytes.insert(ozjBytes.end(), jpgBytes.begin(), jpgBytes.end());
    WriteBytes(workDir.root / "Data" / "TerrainLight.OZJ", ozjBytes);

    REQUIRE(OpenJpegBuffer(validName.data(), terrainLight.data()));
    CHECK(terrainLight[0] >= 0.45f);
    CHECK(terrainLight[0] <= 0.55f);
}
