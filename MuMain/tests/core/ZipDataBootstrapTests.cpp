// Responsibility: Host-side unit tests for the portable zlib-backed ZipDataBootstrap state machine.
// Entry: doctest TEST_CASEs registered under core_zip_data_bootstrap_tests.
// Collaborators: Exercises App/Platform/iOS/ZipDataBootstrap.h/.cpp using programmatically built ZIPs.
// Invariants: Covers normal extract, skip-when-current, config.ini preservation, zip-slip/symlink
// rejection, low-storage rejection, interrupted-staging cleanup, backup recovery, and rollback.
#include "doctest.h"

#include "App/Platform/iOS/ZipDataBootstrap.h"

#include <zlib.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace
{
using PlatformBootstrap::EnsureZipDataBootstrapped;
using PlatformBootstrap::HasValidCompletionMarker;
using PlatformBootstrap::ZipBootstrapOptions;
using PlatformBootstrap::ZipBootstrapResult;
using PlatformBootstrap::ZipBootstrapStatus;

struct TempSandbox
{
    std::filesystem::path root;

    explicit TempSandbox(const std::string& label)
    {
        static std::atomic<int> counter{0};
        const int id = ++counter;
        root = std::filesystem::temp_directory_path() /
               ("mu_zip_bootstrap_test_" + label + "_" + std::to_string(id));
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
        std::filesystem::create_directories(root);
    }

    ~TempSandbox()
    {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
    }
};

struct ZipSpecEntry
{
    std::string   name;
    std::string   payload;
    bool          deflate = false;
    std::uint32_t externalAttributes = 0;
};

void AppendU16LE(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
}

void AppendU32LE(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
    out.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
}

std::vector<std::uint8_t> DeflateRaw(const std::string& input)
{
    z_stream stream{};
    REQUIRE(deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
    std::vector<std::uint8_t> output(compressBound(static_cast<uLong>(input.size())) + 64U);
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.data()));
    stream.avail_in = static_cast<uInt>(input.size());
    stream.next_out = output.data();
    stream.avail_out = static_cast<uInt>(output.size());
    const int rc = deflate(&stream, Z_FINISH);
    REQUIRE(rc == Z_STREAM_END);
    output.resize(stream.total_out);
    deflateEnd(&stream);
    return output;
}

void WriteTestZip(const std::filesystem::path& zipPath, const std::vector<ZipSpecEntry>& entries)
{
    std::vector<std::uint8_t> archive;
    std::vector<std::uint8_t> centralDir;

    for (const ZipSpecEntry& entry : entries)
    {
        const std::uint32_t localOffset = static_cast<std::uint32_t>(archive.size());
        const uLong crc = crc32(
            0L,
            entry.payload.empty() ? Z_NULL : reinterpret_cast<const Bytef*>(entry.payload.data()),
            static_cast<uInt>(entry.payload.size()));
        const std::vector<std::uint8_t> body = entry.deflate
            ? DeflateRaw(entry.payload)
            : std::vector<std::uint8_t>(entry.payload.begin(), entry.payload.end());
        const std::uint16_t method = entry.deflate ? 8U : 0U;

        // Local file header
        AppendU32LE(archive, 0x04034b50U);
        AppendU16LE(archive, 20U);
        AppendU16LE(archive, 0U);
        AppendU16LE(archive, method);
        AppendU16LE(archive, 0U);
        AppendU16LE(archive, 0U);
        AppendU32LE(archive, static_cast<std::uint32_t>(crc));
        AppendU32LE(archive, static_cast<std::uint32_t>(body.size()));
        AppendU32LE(archive, static_cast<std::uint32_t>(entry.payload.size()));
        AppendU16LE(archive, static_cast<std::uint16_t>(entry.name.size()));
        AppendU16LE(archive, 0U);
        archive.insert(archive.end(), entry.name.begin(), entry.name.end());
        archive.insert(archive.end(), body.begin(), body.end());

        // Central directory header
        AppendU32LE(centralDir, 0x02014b50U);
        AppendU16LE(centralDir, 0x031EU);
        AppendU16LE(centralDir, 20U);
        AppendU16LE(centralDir, 0U);
        AppendU16LE(centralDir, method);
        AppendU16LE(centralDir, 0U);
        AppendU16LE(centralDir, 0U);
        AppendU32LE(centralDir, static_cast<std::uint32_t>(crc));
        AppendU32LE(centralDir, static_cast<std::uint32_t>(body.size()));
        AppendU32LE(centralDir, static_cast<std::uint32_t>(entry.payload.size()));
        AppendU16LE(centralDir, static_cast<std::uint16_t>(entry.name.size()));
        AppendU16LE(centralDir, 0U);
        AppendU16LE(centralDir, 0U);
        AppendU16LE(centralDir, 0U);
        AppendU16LE(centralDir, 0U);
        AppendU32LE(centralDir, entry.externalAttributes);
        AppendU32LE(centralDir, localOffset);
        centralDir.insert(centralDir.end(), entry.name.begin(), entry.name.end());
    }

    const std::uint32_t cdOffset = static_cast<std::uint32_t>(archive.size());
    archive.insert(archive.end(), centralDir.begin(), centralDir.end());

    // End of central directory
    AppendU32LE(archive, 0x06054b50U);
    AppendU16LE(archive, 0U);
    AppendU16LE(archive, 0U);
    AppendU16LE(archive, static_cast<std::uint16_t>(entries.size()));
    AppendU16LE(archive, static_cast<std::uint16_t>(entries.size()));
    AppendU32LE(archive, static_cast<std::uint32_t>(centralDir.size()));
    AppendU32LE(archive, cdOffset);
    AppendU16LE(archive, 0U);

    std::ofstream out(zipPath, std::ios::binary | std::ios::trunc);
    REQUIRE(out.good());
    out.write(reinterpret_cast<const char*>(archive.data()), static_cast<std::streamsize>(archive.size()));
    out.close();
    REQUIRE(out.good());
}

std::string ReadTextFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in.good());
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void WriteTextFile(const std::filesystem::path& path, const std::string& content)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    REQUIRE(out.good());
    out << content;
    out.close();
    REQUIRE(out.good());
}
}  // namespace

TEST_CASE("ZipDataBootstrap extracts STORE and DEFLATE entries and skips when up to date")
{
    TempSandbox sandbox("extract_and_skip");
    const auto zipPath = sandbox.root / "game-data.zip";
    const auto dataRoot = sandbox.root / "Documents" / "Data";

    WriteTestZip(zipPath, {
        {"Data/", "", false, 0},
        {"Data/hello.txt", "stored-payload-12345", false, 0},
        {"fonts/readme.txt", std::string(2048, 'A') + "deflated-tail", true, 0},
    });

    ZipBootstrapOptions opts;
    opts.extraStorageAllowanceBytes = 0;

    const ZipBootstrapResult first = EnsureZipDataBootstrapped(zipPath, dataRoot, opts);
    REQUIRE(first.status == ZipBootstrapStatus::Extracted);
    CHECK(first.extractedFileCount == 2);
    CHECK(ReadTextFile(dataRoot / "Data" / "hello.txt") == "stored-payload-12345");
    CHECK(ReadTextFile(dataRoot / "fonts" / "readme.txt") == std::string(2048, 'A') + "deflated-tail");
    CHECK(HasValidCompletionMarker(dataRoot, first.appliedMarker));
    CHECK_FALSE(std::filesystem::exists(sandbox.root / "Documents" / "Data.pending"));
    CHECK_FALSE(std::filesystem::exists(sandbox.root / "Documents" / "Data.backup"));

    // Plant a sentinel file; subsequent launch with the same archive must skip extraction.
    WriteTextFile(dataRoot / "sentinel.txt", "keep-me");
    const ZipBootstrapResult second = EnsureZipDataBootstrapped(zipPath, dataRoot, opts);
    CHECK(second.status == ZipBootstrapStatus::SkippedUpToDate);
    CHECK(ReadTextFile(dataRoot / "sentinel.txt") == "keep-me");
}

TEST_CASE("ZipDataBootstrap preserves existing config.ini on archive upgrade")
{
    TempSandbox sandbox("preserve_config");
    const auto zipV1 = sandbox.root / "game-data-v1.zip";
    const auto zipV2 = sandbox.root / "game-data-v2.zip";
    const auto dataRoot = sandbox.root / "Documents" / "Data";

    WriteTestZip(zipV1, {
        {"Data/asset.txt", "version-1", true, 0},
        {"config.ini", "Server=default\n", false, 0},
    });
    WriteTestZip(zipV2, {
        {"Data/asset.txt", "version-2-updated", true, 0},
        {"config.ini", "Server=default-v2\n", false, 0},
    });

    ZipBootstrapOptions opts;
    opts.extraStorageAllowanceBytes = 0;

    REQUIRE(EnsureZipDataBootstrapped(zipV1, dataRoot, opts).status == ZipBootstrapStatus::Extracted);
    WriteTextFile(dataRoot / "config.ini", "Server=192.168.1.50\nResolution=1920x1080\n");

    const ZipBootstrapResult upgraded = EnsureZipDataBootstrapped(zipV2, dataRoot, opts);
    REQUIRE(upgraded.status == ZipBootstrapStatus::Extracted);
    CHECK(ReadTextFile(dataRoot / "Data" / "asset.txt") == "version-2-updated");
    CHECK(ReadTextFile(dataRoot / "config.ini") == "Server=192.168.1.50\nResolution=1920x1080\n");
}

TEST_CASE("ZipDataBootstrap rejects zip-slip and symlink entries without modifying dataRoot")
{
    const std::vector<ZipSpecEntry> unsafeEntries = {
        {"../escape.txt", "evil", false, 0},
        {"/etc/passwd", "evil", false, 0},
        {"sub/../../escape.txt", "evil", false, 0},
        {"sub\\..\\..\\escape.txt", "evil", false, 0},
        {"Data/link", "/etc/hosts", false, (0120777U << 16U)},
    };

    for (std::size_t i = 0; i < unsafeEntries.size(); ++i)
    {
        TempSandbox sandbox("zipslip_" + std::to_string(i));
        const auto zipPath = sandbox.root / "malicious.zip";
        const auto dataRoot = sandbox.root / "Documents" / "Data";
        WriteTextFile(dataRoot / "existing.txt", "original");

        WriteTestZip(zipPath, {
            {"Data/ok.txt", "fine", false, 0},
            unsafeEntries[i],
        });

        ZipBootstrapOptions opts;
        opts.extraStorageAllowanceBytes = 0;

        const ZipBootstrapResult res = EnsureZipDataBootstrapped(zipPath, dataRoot, opts);
        CHECK(res.status == ZipBootstrapStatus::Failed);
        CHECK_FALSE(res.errorMessage.empty());
        CHECK(ReadTextFile(dataRoot / "existing.txt") == "original");
        CHECK_FALSE(std::filesystem::exists(sandbox.root / "Documents" / "Data.pending"));
        CHECK_FALSE(std::filesystem::exists(sandbox.root / "Documents" / "escape.txt"));
    }
}

TEST_CASE("ZipDataBootstrap rejects extraction when available storage is insufficient")
{
    TempSandbox sandbox("low_storage");
    const auto zipPath = sandbox.root / "game-data.zip";
    const auto dataRoot = sandbox.root / "Documents" / "Data";

    WriteTestZip(zipPath, {
        {"Data/big.bin", std::string(4096, 'Z'), true, 0},
    });

    ZipBootstrapOptions opts;
    opts.extraStorageAllowanceBytes = 1024;
    opts.availableSpaceFn = [](const std::filesystem::path&, std::uint64_t& availableBytes, std::string&) {
        availableBytes = 2048;
        return true;
    };

    const ZipBootstrapResult res = EnsureZipDataBootstrapped(zipPath, dataRoot, opts);
    CHECK(res.status == ZipBootstrapStatus::Failed);
    CHECK(res.errorMessage.find("Insufficient storage") != std::string::npos);
    CHECK_FALSE(std::filesystem::exists(dataRoot));
    CHECK_FALSE(std::filesystem::exists(sandbox.root / "Documents" / "Data.pending"));
}

TEST_CASE("ZipDataBootstrap cleans leftover staging and rolls back on promotion failure")
{
    TempSandbox sandbox("rollback");
    const auto zipPath = sandbox.root / "game-data.zip";
    const auto dataRoot = sandbox.root / "Documents" / "Data";
    const auto stagingDir = sandbox.root / "Documents" / "Data.pending";
    const auto backupDir = sandbox.root / "Documents" / "Data.backup";

    WriteTextFile(dataRoot / "Data" / "good.txt", "stable-v1");
    WriteTextFile(stagingDir / "stale.tmp", "killed-first-launch");
    WriteTestZip(zipPath, {
        {"Data/good.txt", "broken-v2", false, 0},
    });

    ZipBootstrapOptions opts;
    opts.extraStorageAllowanceBytes = 0;
    opts.renameFn = [&](const std::filesystem::path& src, const std::filesystem::path& dst, std::error_code& ec) {
        if (src == stagingDir && dst == dataRoot)
        {
            ec = std::make_error_code(std::errc::io_error);
            return;
        }
        std::filesystem::rename(src, dst, ec);
    };

    const ZipBootstrapResult res = EnsureZipDataBootstrapped(zipPath, dataRoot, opts);
    CHECK(res.status == ZipBootstrapStatus::Failed);
    CHECK(ReadTextFile(dataRoot / "Data" / "good.txt") == "stable-v1");
    CHECK_FALSE(std::filesystem::exists(stagingDir));
    CHECK_FALSE(std::filesystem::exists(backupDir));
}

TEST_CASE("ZipDataBootstrap recovers missing dataRoot from interrupted backup")
{
    TempSandbox sandbox("recover_backup");
    const auto zipPath = sandbox.root / "game-data.zip";
    const auto dataRoot = sandbox.root / "Documents" / "Data";
    const auto backupDir = sandbox.root / "Documents" / "Data.backup";

    WriteTestZip(zipPath, {
        {"Data/file.txt", "v1", false, 0},
    });

    ZipBootstrapOptions opts;
    opts.expectedVersion = "v1-fixed";
    opts.extraStorageAllowanceBytes = 0;

    // Simulate a crash after moving Data -> Data.backup before staging could promote.
    WriteTextFile(backupDir / "Data" / "file.txt", "restored-from-backup");
    WriteTextFile(backupDir / ".openmu-data-version", "v1-fixed");

    const ZipBootstrapResult res = EnsureZipDataBootstrapped(zipPath, dataRoot, opts);
    CHECK(res.status == ZipBootstrapStatus::SkippedUpToDate);
    CHECK(ReadTextFile(dataRoot / "Data" / "file.txt") == "restored-from-backup");
    CHECK_FALSE(std::filesystem::exists(backupDir));
}

TEST_CASE("ZipDataBootstrap inflates multi-chunk >64 KiB deflated entries across chunk boundaries")
{
    TempSandbox sandbox("multichunk_deflate");
    const auto zipPath = sandbox.root / "game-data.zip";
    const auto dataRoot = sandbox.root / "Documents" / "Data";

    // Build an incompressible-ish 192 KiB payload so deflate spans multiple 64 KiB input/output chunks.
    std::string payload(196608, '\0');
    std::uint32_t state = 0x12345678U;
    for (char& ch : payload)
    {
        state = state * 1664525U + 1013904223U;
        ch = static_cast<char>((state >> 24) & 0xFFU);
    }

    WriteTestZip(zipPath, {
        {"Data/World1/Terrain.att", payload, true, 0},
    });

    ZipBootstrapOptions opts;
    opts.extraStorageAllowanceBytes = 0;

    const ZipBootstrapResult res = EnsureZipDataBootstrapped(zipPath, dataRoot, opts);
    CHECK(res.status == ZipBootstrapStatus::Extracted);
    CHECK(ReadTextFile(dataRoot / "Data" / "World1" / "Terrain.att") == payload);
}
