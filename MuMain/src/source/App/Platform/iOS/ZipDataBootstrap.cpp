// Responsibility: Portable synchronous ZIP extraction, validation, and atomic promotion.
// Entry: PlatformBootstrap::EnsureZipDataBootstrapped, PlatformBootstrap::HasValidCompletionMarker.
// Collaborators: Uses system zlib (<zlib.h>) for raw DEFLATE decompression and CRC32 checks.
// Invariants: All archive paths are sanitized before filesystem access; staging is always cleaned
// on failure and backup is restored if promotion fails.
#include "ZipDataBootstrap.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <vector>

namespace PlatformBootstrap
{
namespace
{
constexpr std::uint32_t kEocdSignature = 0x06054b50U;
constexpr std::uint32_t kZip64EocdLocatorSignature = 0x07064b50U;
constexpr std::uint32_t kZip64EocdSignature = 0x06064b50U;
constexpr std::uint32_t kCentralDirSignature = 0x02014b50U;
constexpr std::uint32_t kLocalHeaderSignature = 0x04034b50U;
constexpr std::uint16_t kZip64ExtraFieldTag = 0x0001U;
constexpr std::uint16_t kCompressionStore = 0U;
constexpr std::uint16_t kCompressionDeflate = 8U;
constexpr std::size_t   kEocdMinSize = 22U;
constexpr std::size_t   kMaxZipCommentSize = 65535U;
constexpr std::size_t   kCentralDirFixedSize = 46U;
constexpr std::size_t   kLocalHeaderFixedSize = 30U;
constexpr std::size_t   kIoBufferBytes = 64U * 1024U;
constexpr std::uint32_t kUnixFileTypeMask = 0170000U;
constexpr std::uint32_t kUnixSymlinkType = 0120000U;

struct ZipEntryInfo
{
    std::string   rawName;
    std::uint16_t compressionMethod = 0;
    std::uint32_t crc32 = 0;
    std::uint64_t compressedSize = 0;
    std::uint64_t uncompressedSize = 0;
    std::uint64_t localHeaderOffset = 0;
    std::uint32_t externalAttributes = 0;
};

struct ZipDirectorySummary
{
    std::vector<ZipEntryInfo> entries;
    std::uint64_t             totalExpandedBytes = 0;
    std::string               fingerprint;
};

struct ZlibInflateGuard
{
    z_stream stream{};
    bool     initialized = false;

    ~ZlibInflateGuard()
    {
        if (initialized)
        {
            inflateEnd(&stream);
        }
    }
};

std::uint16_t ReadU16LE(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8U);
}

std::uint32_t ReadU32LE(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8U) |
           (static_cast<std::uint32_t>(data[2]) << 16U) | (static_cast<std::uint32_t>(data[3]) << 24U);
}

std::uint64_t ReadU64LE(const std::uint8_t* data) noexcept
{
    const std::uint64_t lo = ReadU32LE(data);
    const std::uint64_t hi = ReadU32LE(data + 4);
    return lo | (hi << 32U);
}

std::string TrimAscii(std::string_view input)
{
    std::size_t begin = 0;
    while (begin < input.size() && std::isspace(static_cast<unsigned char>(input[begin])) != 0)
    {
        ++begin;
    }
    std::size_t end = input.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(input[end - 1])) != 0)
    {
        --end;
    }
    return std::string(input.substr(begin, end - begin));
}

std::filesystem::path NormalizeDataRoot(const std::filesystem::path& dataRoot)
{
    std::filesystem::path normalized = dataRoot.lexically_normal();
    while (normalized.filename().empty() && normalized.has_parent_path() && normalized != normalized.root_path())
    {
        normalized = normalized.parent_path();
    }
    return normalized;
}

void RemoveTreeBestEffort(const std::filesystem::path& path)
{
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
}

bool RenameDirectory(
    const std::filesystem::path& source,
    const std::filesystem::path& destination,
    const ZipBootstrapOptions& options,
    std::error_code& error)
{
    error.clear();
    if (options.renameFn)
    {
        options.renameFn(source, destination, error);
    }
    else
    {
        std::filesystem::rename(source, destination, error);
    }
    return !error;
}

bool ReadExactAt(
    std::ifstream& stream,
    std::uint64_t offset,
    void* destination,
    std::size_t byteCount)
{
    stream.clear();
    stream.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!stream)
    {
        return false;
    }
    stream.read(reinterpret_cast<char*>(destination), static_cast<std::streamsize>(byteCount));
    return stream.gcount() == static_cast<std::streamsize>(byteCount);
}

bool ReadZip64Eocd(
    std::ifstream& stream,
    std::uint64_t eocdOffset,
    std::uint64_t& entryCount,
    std::uint64_t& centralDirSize,
    std::uint64_t& centralDirOffset,
    std::string& errorMessage)
{
    if (eocdOffset < 20U)
    {
        errorMessage = "ZIP64 locator missing before EOCD.";
        return false;
    }
    std::array<std::uint8_t, 20> locator{};
    if (!ReadExactAt(stream, eocdOffset - 20U, locator.data(), locator.size()) ||
        ReadU32LE(locator.data()) != kZip64EocdLocatorSignature)
    {
        errorMessage = "Invalid ZIP64 end-of-central-directory locator.";
        return false;
    }
    const std::uint64_t zip64Offset = ReadU64LE(locator.data() + 8);
    std::array<std::uint8_t, 56> record{};
    if (!ReadExactAt(stream, zip64Offset, record.data(), record.size()) ||
        ReadU32LE(record.data()) != kZip64EocdSignature)
    {
        errorMessage = "Invalid ZIP64 end-of-central-directory record.";
        return false;
    }
    entryCount = ReadU64LE(record.data() + 32);
    centralDirSize = ReadU64LE(record.data() + 40);
    centralDirOffset = ReadU64LE(record.data() + 48);
    return true;
}

bool LocateCentralDirectory(
    std::ifstream& stream,
    std::uint64_t fileSizeBytes,
    std::uint64_t& entryCount,
    std::uint64_t& centralDirSize,
    std::uint64_t& centralDirOffset,
    std::string& errorMessage)
{
    if (fileSizeBytes < kEocdMinSize)
    {
        errorMessage = "Archive is too small to be a valid ZIP file.";
        return false;
    }
    const std::size_t windowBytes = static_cast<std::size_t>(
        std::min<std::uint64_t>(fileSizeBytes, kEocdMinSize + kMaxZipCommentSize));
    const std::uint64_t windowStart = fileSizeBytes - windowBytes;
    std::vector<std::uint8_t> tail(windowBytes);
    if (!ReadExactAt(stream, windowStart, tail.data(), tail.size()))
    {
        errorMessage = "Failed to read ZIP end-of-central-directory.";
        return false;
    }

    for (std::size_t pos = windowBytes - kEocdMinSize + 1; pos-- > 0;)
    {
        const std::uint8_t* candidate = tail.data() + pos;
        if (ReadU32LE(candidate) != kEocdSignature)
        {
            continue;
        }
        const std::uint16_t commentLen = ReadU16LE(candidate + 20);
        if (pos + kEocdMinSize + commentLen != windowBytes)
        {
            continue;
        }
        entryCount = ReadU16LE(candidate + 10);
        centralDirSize = ReadU32LE(candidate + 12);
        centralDirOffset = ReadU32LE(candidate + 16);
        const bool needsZip64 =
            entryCount == 0xFFFFU || centralDirSize == 0xFFFFFFFFU || centralDirOffset == 0xFFFFFFFFU;
        if (needsZip64)
        {
            return ReadZip64Eocd(
                stream, windowStart + pos, entryCount, centralDirSize, centralDirOffset, errorMessage);
        }
        return true;
    }
    errorMessage = "ZIP end-of-central-directory signature not found.";
    return false;
}

bool ApplyZip64ExtraField(
    const std::uint8_t* extraData,
    std::size_t extraLen,
    ZipEntryInfo& entry)
{
    const bool needUncompressed = entry.uncompressedSize == 0xFFFFFFFFU;
    const bool needCompressed = entry.compressedSize == 0xFFFFFFFFU;
    const bool needOffset = entry.localHeaderOffset == 0xFFFFFFFFU;
    bool foundZip64 = false;
    std::size_t offset = 0;
    while (offset + 4U <= extraLen)
    {
        const std::uint16_t headerId = ReadU16LE(extraData + offset);
        const std::uint16_t fieldSize = ReadU16LE(extraData + offset + 2);
        offset += 4U;
        if (offset + fieldSize > extraLen)
        {
            return false;
        }
        if (headerId != kZip64ExtraFieldTag)
        {
            offset += fieldSize;
            continue;
        }
        foundZip64 = true;
        std::size_t cursor = offset;
        const std::size_t fieldEnd = offset + fieldSize;
        if (needUncompressed)
        {
            if (cursor + 8U > fieldEnd)
                return false;
            entry.uncompressedSize = ReadU64LE(extraData + cursor);
            cursor += 8U;
        }
        if (needCompressed)
        {
            if (cursor + 8U > fieldEnd)
                return false;
            entry.compressedSize = ReadU64LE(extraData + cursor);
            cursor += 8U;
        }
        if (needOffset)
        {
            if (cursor + 8U > fieldEnd)
                return false;
            entry.localHeaderOffset = ReadU64LE(extraData + cursor);
        }
        return true;
    }
    return foundZip64 || (!needUncompressed && !needCompressed && !needOffset);
}

std::string FormatFingerprint(std::uint64_t fileSizeBytes, std::uint32_t cdCrc32)
{
    std::ostringstream out;
    out << "v1:" << fileSizeBytes << ":" << std::hex << std::setw(8) << std::setfill('0') << cdCrc32;
    return out.str();
}

bool ParseCentralDirectoryEntries(
    const std::vector<std::uint8_t>& cdBuffer,
    std::uint64_t entryCount,
    ZipDirectorySummary& summary,
    std::string& errorMessage)
{
    std::size_t offset = 0;
    summary.entries.reserve(static_cast<std::size_t>(std::min<std::uint64_t>(entryCount, 65536U)));
    for (std::uint64_t index = 0; index < entryCount; ++index)
    {
        if (offset + kCentralDirFixedSize > cdBuffer.size() ||
            ReadU32LE(cdBuffer.data() + offset) != kCentralDirSignature)
        {
            errorMessage = "Corrupted ZIP central directory entry.";
            return false;
        }
        const std::uint8_t* hdr = cdBuffer.data() + offset;
        const std::uint16_t nameLen = ReadU16LE(hdr + 28);
        const std::uint16_t extraLen = ReadU16LE(hdr + 30);
        const std::uint16_t commentLen = ReadU16LE(hdr + 32);
        const std::size_t recordEnd = offset + kCentralDirFixedSize + nameLen + extraLen + commentLen;
        if (recordEnd > cdBuffer.size())
        {
            errorMessage = "Truncated ZIP central directory record.";
            return false;
        }

        ZipEntryInfo entry;
        entry.compressionMethod = ReadU16LE(hdr + 10);
        entry.crc32 = ReadU32LE(hdr + 16);
        entry.compressedSize = ReadU32LE(hdr + 20);
        entry.uncompressedSize = ReadU32LE(hdr + 24);
        entry.externalAttributes = ReadU32LE(hdr + 38);
        entry.localHeaderOffset = ReadU32LE(hdr + 42);
        entry.rawName.assign(reinterpret_cast<const char*>(hdr + kCentralDirFixedSize), nameLen);
        if (!ApplyZip64ExtraField(hdr + kCentralDirFixedSize + nameLen, extraLen, entry))
        {
            errorMessage = "Malformed ZIP64 extra field in central directory.";
            return false;
        }
        if (summary.totalExpandedBytes > std::numeric_limits<std::uint64_t>::max() - entry.uncompressedSize)
        {
            errorMessage = "Archive expanded size overflows 64-bit integer.";
            return false;
        }
        summary.totalExpandedBytes += entry.uncompressedSize;
        summary.entries.push_back(std::move(entry));
        offset = recordEnd;
    }
    return true;
}

bool ReadCentralDirectory(
    std::ifstream& stream,
    std::uint64_t fileSizeBytes,
    ZipDirectorySummary& summary,
    std::string& errorMessage)
{
    std::uint64_t entryCount = 0;
    std::uint64_t centralDirSize = 0;
    std::uint64_t centralDirOffset = 0;
    if (!LocateCentralDirectory(
            stream, fileSizeBytes, entryCount, centralDirSize, centralDirOffset, errorMessage))
    {
        return false;
    }
    if (centralDirOffset > fileSizeBytes || centralDirSize > fileSizeBytes - centralDirOffset)
    {
        errorMessage = "ZIP central directory bounds exceed archive size.";
        return false;
    }
    std::vector<std::uint8_t> cdBuffer(static_cast<std::size_t>(centralDirSize));
    if (centralDirSize > 0 && !ReadExactAt(stream, centralDirOffset, cdBuffer.data(), cdBuffer.size()))
    {
        errorMessage = "Failed to read ZIP central directory.";
        return false;
    }
    const uLong cdCrc = crc32(
        0L, cdBuffer.empty() ? Z_NULL : cdBuffer.data(), static_cast<uInt>(cdBuffer.size()));
    summary.fingerprint = FormatFingerprint(fileSizeBytes, static_cast<std::uint32_t>(cdCrc));
    return ParseCentralDirectoryEntries(cdBuffer, entryCount, summary, errorMessage);
}

bool SanitizeZipEntryPath(
    const ZipEntryInfo& entry,
    std::filesystem::path& relativePathOut,
    bool& isDirectoryOut,
    std::string& errorMessage)
{
    if ((entry.externalAttributes >> 16U & kUnixFileTypeMask) == kUnixSymlinkType)
    {
        errorMessage = "Unsafe symlink entry in game data: " + entry.rawName;
        return false;
    }
    if (entry.rawName.empty() || entry.rawName.find('\0') != std::string::npos)
    {
        errorMessage = "Invalid empty or NUL entry name in game data.";
        return false;
    }
    std::string normalized = entry.rawName;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');
    const bool hasDrivePrefix =
        normalized.size() >= 2 && std::isalpha(static_cast<unsigned char>(normalized[0])) != 0 && normalized[1] == ':';
    if (normalized.front() == '/' || hasDrivePrefix)
    {
        errorMessage = "Unsafe absolute path in game data: " + entry.rawName;
        return false;
    }

    isDirectoryOut = normalized.back() == '/';
    std::filesystem::path relative;
    std::size_t start = 0;
    while (start < normalized.size())
    {
        const std::size_t slash = normalized.find('/', start);
        const std::string_view part =
            slash == std::string::npos ? std::string_view(normalized).substr(start)
                                       : std::string_view(normalized).substr(start, slash - start);
        if (part == "..")
        {
            errorMessage = "Unsafe path in game data: " + entry.rawName;
            return false;
        }
        if (!part.empty() && part != ".")
        {
            relative /= std::string(part);
        }
        if (slash == std::string::npos)
        {
            break;
        }
        start = slash + 1;
    }
    if (relative.empty() && !isDirectoryOut)
    {
        errorMessage = "Unsafe empty path in game data: " + entry.rawName;
        return false;
    }
    relativePathOut = std::move(relative);
    return true;
}

bool IsPathWithinRoot(const std::filesystem::path& root, const std::filesystem::path& candidate)
{
    const std::filesystem::path normRoot = root.lexically_normal();
    const std::filesystem::path normCandidate = candidate.lexically_normal();
    auto rootIt = normRoot.begin();
    auto candIt = normCandidate.begin();
    for (; rootIt != normRoot.end(); ++rootIt, ++candIt)
    {
        if (candIt == normCandidate.end() || *candIt != *rootIt)
        {
            return false;
        }
    }
    return true;
}

bool CopyStoredEntry(
    std::ifstream& archive,
    std::ofstream& output,
    const ZipEntryInfo& entry,
    std::string& errorMessage)
{
    if (entry.compressedSize != entry.uncompressedSize)
    {
        errorMessage = "Stored ZIP entry size mismatch: " + entry.rawName;
        return false;
    }
    std::vector<std::uint8_t> buffer(kIoBufferBytes);
    std::uint64_t remaining = entry.compressedSize;
    uLong actualCrc = crc32(0L, Z_NULL, 0);
    while (remaining > 0)
    {
        const std::size_t chunkBytes =
            static_cast<std::size_t>(std::min<std::uint64_t>(remaining, buffer.size()));
        archive.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(chunkBytes));
        if (archive.gcount() != static_cast<std::streamsize>(chunkBytes))
        {
            errorMessage = "Unexpected EOF reading stored entry: " + entry.rawName;
            return false;
        }
        output.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(chunkBytes));
        if (!output)
        {
            errorMessage = "Failed writing extracted file: " + entry.rawName;
            return false;
        }
        actualCrc = crc32(actualCrc, buffer.data(), static_cast<uInt>(chunkBytes));
        remaining -= chunkBytes;
    }
    if (static_cast<std::uint32_t>(actualCrc) != entry.crc32)
    {
        errorMessage = "CRC32 mismatch extracting entry: " + entry.rawName;
        return false;
    }
    return true;
}

bool InflateEntryChunk(
    ZlibInflateGuard& guard,
    std::vector<std::uint8_t>& outBuf,
    std::ofstream& output,
    const ZipEntryInfo& entry,
    std::uint64_t& writtenBytes,
    uLong& actualCrc,
    bool& streamEnded,
    std::string& errorMessage)
{
    do
    {
        guard.stream.next_out = outBuf.data();
        guard.stream.avail_out = static_cast<uInt>(outBuf.size());
        const int rc = inflate(&guard.stream, Z_NO_FLUSH);
        if (rc == Z_BUF_ERROR && guard.stream.avail_in == 0)
        {
            return true;
        }
        if (rc != Z_OK && rc != Z_STREAM_END)
        {
            errorMessage = "zlib inflate failed for entry: " + entry.rawName;
            return false;
        }
        const std::size_t produced = outBuf.size() - guard.stream.avail_out;
        if (produced > 0)
        {
            if (writtenBytes + produced > entry.uncompressedSize)
            {
                errorMessage = "Decompressed entry exceeds declared size: " + entry.rawName;
                return false;
            }
            output.write(reinterpret_cast<const char*>(outBuf.data()), static_cast<std::streamsize>(produced));
            if (!output)
            {
                errorMessage = "Failed writing inflated file: " + entry.rawName;
                return false;
            }
            actualCrc = crc32(actualCrc, outBuf.data(), static_cast<uInt>(produced));
            writtenBytes += produced;
        }
        if (rc == Z_STREAM_END)
        {
            streamEnded = true;
            return true;
        }
    } while (guard.stream.avail_out == 0);
    return true;
}

bool InflateDeflatedEntry(
    std::ifstream& archive,
    std::ofstream& output,
    const ZipEntryInfo& entry,
    std::string& errorMessage)
{
    ZlibInflateGuard guard;
    if (inflateInit2(&guard.stream, -MAX_WBITS) != Z_OK)
    {
        errorMessage = "Failed to initialize zlib inflate stream.";
        return false;
    }
    guard.initialized = true;

    std::vector<std::uint8_t> inBuf(kIoBufferBytes);
    std::vector<std::uint8_t> outBuf(kIoBufferBytes);
    std::uint64_t remainingCompressed = entry.compressedSize;
    std::uint64_t writtenBytes = 0;
    uLong actualCrc = crc32(0L, Z_NULL, 0);
    bool streamEnded = false;

    while (!streamEnded)
    {
        if (remainingCompressed == 0)
        {
            errorMessage = "Truncated deflate stream for entry: " + entry.rawName;
            return false;
        }
        const std::size_t chunkBytes =
            static_cast<std::size_t>(std::min<std::uint64_t>(remainingCompressed, inBuf.size()));
        archive.read(reinterpret_cast<char*>(inBuf.data()), static_cast<std::streamsize>(chunkBytes));
        if (archive.gcount() != static_cast<std::streamsize>(chunkBytes))
        {
            errorMessage = "Unexpected EOF reading deflated entry: " + entry.rawName;
            return false;
        }
        remainingCompressed -= chunkBytes;
        guard.stream.next_in = inBuf.data();
        guard.stream.avail_in = static_cast<uInt>(chunkBytes);
        if (!InflateEntryChunk(
                guard, outBuf, output, entry, writtenBytes, actualCrc, streamEnded, errorMessage))
        {
            return false;
        }
    }

    if (writtenBytes != entry.uncompressedSize || static_cast<std::uint32_t>(actualCrc) != entry.crc32)
    {
        errorMessage = "Size or CRC32 mismatch after inflating entry: " + entry.rawName;
        return false;
    }
    return true;
}

bool WriteZipEntryPayload(
    std::ifstream& archive,
    const ZipEntryInfo& entry,
    const std::filesystem::path& destination,
    std::string& errorMessage)
{
    std::array<std::uint8_t, kLocalHeaderFixedSize> localHeader{};
    if (!ReadExactAt(archive, entry.localHeaderOffset, localHeader.data(), localHeader.size()) ||
        ReadU32LE(localHeader.data()) != kLocalHeaderSignature)
    {
        errorMessage = "Invalid ZIP local file header for: " + entry.rawName;
        return false;
    }
    const std::uint64_t dataOffset = entry.localHeaderOffset + kLocalHeaderFixedSize +
                                     ReadU16LE(localHeader.data() + 26) + ReadU16LE(localHeader.data() + 28);
    archive.clear();
    archive.seekg(static_cast<std::streamoff>(dataOffset), std::ios::beg);
    if (!archive)
    {
        errorMessage = "Failed to seek to ZIP entry payload: " + entry.rawName;
        return false;
    }

    std::ofstream output(destination, std::ios::binary | std::ios::trunc);
    if (!output)
    {
        errorMessage = "Unable to open output file: " + destination.string();
        return false;
    }

    bool ok = false;
    if (entry.compressionMethod == kCompressionStore)
    {
        ok = CopyStoredEntry(archive, output, entry, errorMessage);
    }
    else if (entry.compressionMethod == kCompressionDeflate)
    {
        ok = InflateDeflatedEntry(archive, output, entry, errorMessage);
    }
    else
    {
        errorMessage = "Unsupported ZIP compression method for: " + entry.rawName;
    }
    output.close();
    if (!ok || !output)
    {
        if (errorMessage.empty())
        {
            errorMessage = "Failed finalizing extracted file: " + destination.string();
        }
        return false;
    }
    return true;
}

bool ExtractSingleEntry(
    std::ifstream& archive,
    const std::filesystem::path& stagingDir,
    const ZipEntryInfo& entry,
    std::uint64_t& extractedFiles,
    std::uint64_t& extractedBytes,
    std::string& errorMessage)
{
    std::filesystem::path relativePath;
    bool isDirectory = false;
    if (!SanitizeZipEntryPath(entry, relativePath, isDirectory, errorMessage))
    {
        return false;
    }
    if (relativePath.empty())
    {
        return true;
    }
    const std::filesystem::path destination = stagingDir / relativePath;
    if (!IsPathWithinRoot(stagingDir, destination))
    {
        errorMessage = "Unsafe path escapes staging root: " + entry.rawName;
        return false;
    }

    std::error_code fsError;
    if (isDirectory)
    {
        std::filesystem::create_directories(destination, fsError);
        if (fsError)
        {
            errorMessage = "Unable to create directory: " + destination.string();
            return false;
        }
        return true;
    }

    std::filesystem::create_directories(destination.parent_path(), fsError);
    if (fsError)
    {
        errorMessage = "Unable to create parent directory for: " + destination.string();
        return false;
    }

    if (!WriteZipEntryPayload(archive, entry, destination, errorMessage))
    {
        return false;
    }
    ++extractedFiles;
    extractedBytes += entry.uncompressedSize;
    return true;
}

bool CheckAvailableStorage(
    const std::filesystem::path& parentDir,
    const std::filesystem::path& dataRoot,
    std::uint64_t expandedBytes,
    const ZipBootstrapOptions& options,
    std::string& errorMessage)
{
    if (expandedBytes == 0)
    {
        return true;
    }
    std::error_code fsError;
    const std::filesystem::path existingConfig = dataRoot / kConfigFileName;
    std::uint64_t configAllowanceBytes = 0;
    if (std::filesystem::is_regular_file(existingConfig, fsError))
    {
        const std::uint64_t configBytes = std::filesystem::file_size(existingConfig, fsError);
        configAllowanceBytes = fsError ? kMinimumConfigAllowanceBytes
                                       : std::max(kMinimumConfigAllowanceBytes, configBytes);
    }
    const std::uint64_t requiredBytes =
        expandedBytes + options.extraStorageAllowanceBytes + configAllowanceBytes;

    std::uint64_t availableBytes = 0;
    if (options.availableSpaceFn)
    {
        if (!options.availableSpaceFn(parentDir, availableBytes, errorMessage))
        {
            return false;
        }
    }
    else
    {
        const std::filesystem::space_info spaceInfo = std::filesystem::space(parentDir, fsError);
        if (fsError)
        {
            errorMessage = "Failed to query available disk space: " + fsError.message();
            return false;
        }
        availableBytes = spaceInfo.available;
    }

    if (availableBytes < requiredBytes)
    {
        const std::uint64_t shortfallBytes = requiredBytes - availableBytes;
        errorMessage = "Insufficient storage to extract game-data.zip (short by " +
                       std::to_string(shortfallBytes) + " bytes).";
        return false;
    }
    return true;
}

bool PreserveExistingConfigAndWriteMarker(
    const std::filesystem::path& dataRoot,
    const std::filesystem::path& stagingDir,
    std::string_view markerValue,
    std::string& errorMessage)
{
    std::error_code fsError;
    const std::filesystem::path existingConfig = dataRoot / kConfigFileName;
    if (std::filesystem::is_regular_file(existingConfig, fsError))
    {
        std::filesystem::copy_file(
            existingConfig,
            stagingDir / kConfigFileName,
            std::filesystem::copy_options::overwrite_existing,
            fsError);
        if (fsError)
        {
            errorMessage = "Failed to preserve existing config.ini: " + fsError.message();
            return false;
        }
    }

    std::ofstream markerStream(stagingDir / kVersionMarkerFileName, std::ios::binary | std::ios::trunc);
    if (!markerStream)
    {
        errorMessage = "Failed to open completion marker for writing.";
        return false;
    }
    markerStream.write(markerValue.data(), static_cast<std::streamsize>(markerValue.size()));
    markerStream.close();
    if (!markerStream)
    {
        errorMessage = "Failed to write completion marker.";
        return false;
    }
    return true;
}

bool PromoteStagingToDataRoot(
    const std::filesystem::path& stagingDir,
    const std::filesystem::path& dataRoot,
    const std::filesystem::path& backupDir,
    const ZipBootstrapOptions& options,
    std::string& errorMessage)
{
    RemoveTreeBestEffort(backupDir);
    std::error_code fsError;
    const bool hadExistingRoot = std::filesystem::exists(dataRoot, fsError);
    if (hadExistingRoot)
    {
        if (!RenameDirectory(dataRoot, backupDir, options, fsError))
        {
            errorMessage = "Failed to move existing data root to backup: " + fsError.message();
            return false;
        }
    }

    if (!RenameDirectory(stagingDir, dataRoot, options, fsError))
    {
        errorMessage = "Failed to promote staged game data: " + fsError.message();
        std::error_code rollbackError;
        if (!std::filesystem::exists(dataRoot, rollbackError) &&
            std::filesystem::exists(backupDir, rollbackError))
        {
            RenameDirectory(backupDir, dataRoot, options, rollbackError);
        }
        return false;
    }

    RemoveTreeBestEffort(backupDir);
    return true;
}
bool StageAndPromoteArchive(
    std::ifstream& archive,
    const ZipDirectorySummary& summary,
    const std::filesystem::path& parentDir,
    const std::filesystem::path& dataRoot,
    const std::filesystem::path& stagingDir,
    const std::filesystem::path& backupDir,
    std::string_view expectedMarker,
    const ZipBootstrapOptions& options,
    ZipBootstrapResult& result)
{
    std::error_code fsError;
    RemoveTreeBestEffort(stagingDir);
    if (std::filesystem::exists(dataRoot, fsError) && std::filesystem::exists(backupDir, fsError))
    {
        RemoveTreeBestEffort(backupDir);
    }

    std::filesystem::create_directories(parentDir, fsError);
    if (fsError)
    {
        result.errorMessage = "Unable to create parent directory: " + parentDir.string();
        return false;
    }
    if (!CheckAvailableStorage(parentDir, dataRoot, summary.totalExpandedBytes, options, result.errorMessage))
    {
        return false;
    }

    std::filesystem::create_directories(stagingDir, fsError);
    if (fsError)
    {
        result.errorMessage = "Unable to create staging directory: " + stagingDir.string();
        return false;
    }

    for (const ZipEntryInfo& entry : summary.entries)
    {
        if (!ExtractSingleEntry(
                archive, stagingDir, entry, result.extractedFileCount, result.extractedBytes, result.errorMessage))
        {
            RemoveTreeBestEffort(stagingDir);
            return false;
        }
    }

    if (!PreserveExistingConfigAndWriteMarker(dataRoot, stagingDir, expectedMarker, result.errorMessage) ||
        !PromoteStagingToDataRoot(stagingDir, dataRoot, backupDir, options, result.errorMessage))
    {
        RemoveTreeBestEffort(stagingDir);
        return false;
    }
    return true;
}
}  // namespace

bool HasValidCompletionMarker(
    const std::filesystem::path& dataRoot,
    std::string_view expectedMarker)
{
    if (dataRoot.empty() || expectedMarker.empty())
    {
        return false;
    }
    std::error_code fsError;
    const std::filesystem::path markerPath = dataRoot / kVersionMarkerFileName;
    if (!std::filesystem::is_regular_file(markerPath, fsError))
    {
        return false;
    }
    std::ifstream input(markerPath, std::ios::binary);
    if (!input)
    {
        return false;
    }
    std::string content(256, '\0');
    input.read(content.data(), static_cast<std::streamsize>(content.size()));
    content.resize(static_cast<std::size_t>(input.gcount()));
    return TrimAscii(content) == TrimAscii(expectedMarker);
}

ZipBootstrapResult EnsureZipDataBootstrapped(
    const std::filesystem::path& archivePath,
    const std::filesystem::path& rawDataRoot,
    const ZipBootstrapOptions& options)
{
    ZipBootstrapResult result;
    const std::filesystem::path dataRoot = NormalizeDataRoot(rawDataRoot);
    if (dataRoot.empty() || dataRoot.filename().empty())
    {
        result.errorMessage = "Target data root path is invalid.";
        return result;
    }

    const std::filesystem::path parentDir =
        dataRoot.has_parent_path() ? dataRoot.parent_path() : std::filesystem::path(".");
    const std::string baseName = dataRoot.filename().string();
    const std::filesystem::path stagingDir = parentDir / (baseName + ".pending");
    const std::filesystem::path backupDir = parentDir / (baseName + ".backup");

    std::error_code fsError;
    if (!std::filesystem::exists(dataRoot, fsError) && std::filesystem::exists(backupDir, fsError))
    {
        RenameDirectory(backupDir, dataRoot, options, fsError);
    }

    if (!std::filesystem::is_regular_file(archivePath, fsError))
    {
        result.errorMessage = "Bundled archive does not exist: " + archivePath.string();
        return result;
    }
    const std::uint64_t archiveSizeBytes = std::filesystem::file_size(archivePath, fsError);
    std::ifstream archive(archivePath, std::ios::binary);
    if (fsError || !archive)
    {
        result.errorMessage = "Unable to open bundled archive: " + archivePath.string();
        return result;
    }

    ZipDirectorySummary summary;
    if (!ReadCentralDirectory(archive, archiveSizeBytes, summary, result.errorMessage))
    {
        return result;
    }
    const std::string expectedMarker =
        options.expectedVersion.empty() ? summary.fingerprint : options.expectedVersion;
    result.appliedMarker = expectedMarker;

    if (HasValidCompletionMarker(dataRoot, expectedMarker))
    {
        RemoveTreeBestEffort(stagingDir);
        RemoveTreeBestEffort(backupDir);
        result.status = ZipBootstrapStatus::SkippedUpToDate;
        return result;
    }

    if (StageAndPromoteArchive(
            archive, summary, parentDir, dataRoot, stagingDir, backupDir, expectedMarker, options, result))
    {
        result.status = ZipBootstrapStatus::Extracted;
    }
    return result;
}
}  // namespace PlatformBootstrap
