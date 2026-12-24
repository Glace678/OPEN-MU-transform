// Responsibility: Portable synchronous ZIP bootstrapper for bundled game-data.zip.
// Entry: PlatformBootstrap::EnsureZipDataBootstrapped, PlatformBootstrap::HasValidCompletionMarker.
// Collaborators: Called by App/Platform/iOS/main.mm and host-side CTest unit tests; uses system zlib.
// Invariants: Never mutates dataRoot in-place; extracts to sibling .pending staging dir, rejects
// zip-slip paths and symlinks, preserves existing config.ini, writes .openmu-data-version, and
// swaps atomically via sibling .backup with rollback on promotion failure.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <system_error>

namespace PlatformBootstrap
{
inline constexpr const char* kVersionMarkerFileName = ".openmu-data-version";
inline constexpr const char* kConfigFileName = "config.ini";
inline constexpr std::uint64_t kDefaultExtraStorageAllowanceBytes = 256ULL * 1024ULL * 1024ULL;
inline constexpr std::uint64_t kMinimumConfigAllowanceBytes = 4096ULL;

enum class ZipBootstrapStatus
{
    SkippedUpToDate,
    Extracted,
    Failed,
};

struct ZipBootstrapOptions
{
    // Optional explicit completion marker. When empty, a deterministic fingerprint
    // derived from archive file size and Central Directory CRC32 is used.
    std::string expectedVersion;

    // Extra free-space headroom required beyond expanded archive bytes.
    std::uint64_t extraStorageAllowanceBytes = kDefaultExtraStorageAllowanceBytes;

    // Optional disk-space provider override for deterministic unit tests.
    std::function<bool(const std::filesystem::path&, std::uint64_t&, std::string&)> availableSpaceFn;

    // Optional directory-rename override for deterministic promotion-rollback tests.
    std::function<void(const std::filesystem::path&, const std::filesystem::path&, std::error_code&)> renameFn;
};

struct ZipBootstrapResult
{
    ZipBootstrapStatus status = ZipBootstrapStatus::Failed;
    std::string        appliedMarker;
    std::string        errorMessage;
    std::uint64_t      extractedFileCount = 0;
    std::uint64_t      extractedBytes = 0;
};

bool HasValidCompletionMarker(
    const std::filesystem::path& dataRoot,
    std::string_view expectedMarker);

ZipBootstrapResult EnsureZipDataBootstrapped(
    const std::filesystem::path& archivePath,
    const std::filesystem::path& dataRoot,
    const ZipBootstrapOptions& options = {});
}  // namespace PlatformBootstrap
