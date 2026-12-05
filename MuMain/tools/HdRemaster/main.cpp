// Pure offline client-data baker. Does not link to a renderer or open a GL context.
#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
#include <limits>

#include <turbojpeg.h>
#include "Render/Models/BMDHDRemaster.h"
#include "Render/Sprites/TextureHDRemaster.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <fcntl.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{
namespace fs = std::filesystem;

constexpr std::array<std::string_view, 3> Groups{"player", "monster", "npc"};
constexpr std::uintmax_t MaxBmdBytes = 128u * 1024 * 1024;
constexpr std::uintmax_t MaxTextureBytes = 4096u * 4096 * 4 + (1u << 20);

struct UsageError : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

struct Arguments
{
    fs::path input;
    fs::path output;
    int scale = 4;
    int maxSize = 4096;
    bool help = false;
};

struct Entry
{
    fs::path relative;
    bool directory = false;
    std::string extension;
};

// Generic UTF-8 preserves native spelling of every exported path.
std::string text(const fs::path& path)
{
    const auto utf8 = path.generic_u8string();
    return {utf8.begin(), utf8.end()};
}

std::string asciiFold(std::string value)
{
    for (auto& c : value)
        if ('A' <= c && c <= 'Z')
            c = static_cast<char>(c + ('a' - 'A'));
    return value;
}

constexpr auto NoCase = [](const fs::path& path) { return asciiFold(text(path)); };

bool existsLexically(const fs::path& path)
{
    std::error_code error;
    const auto status = fs::symlink_status(path, error);
    if (error && error != std::errc::no_such_file_or_directory)
        throw fs::filesystem_error("examining path", path, error);
    return fs::exists(status);
}

void rejectLink(const fs::path& path)
{
    if (fs::is_symlink(fs::symlink_status(path)))
        throw std::runtime_error("Symbolic link refused: " + text(path));
#ifdef _WIN32
    const auto attr = GetFileAttributesW(path.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT))
        throw std::runtime_error("Windows reparse point refused: " + text(path));
#endif
}

void rejectLinkedAncestors(const fs::path& path)
{
    for (auto current = path; !current.empty();)
    {
        rejectLink(current);
        const auto parent = current.parent_path();
        if (parent == current)
            break;
        current = parent;
    }
}

bool nested(const fs::path& tree, const fs::path& candidate)
{
    auto i = tree.begin(), j = candidate.begin();
    while (i != tree.end() && j != candidate.end() && NoCase(*i) == NoCase(*j))
        ++i, ++j;
    return i == tree.end();
}

void portableName(const fs::path& path)
{
    const auto name = text(path.filename());
    if (name.empty() || name.back() == '.' || name.back() == ' ' ||
        name.find_first_of("<>:\"/\\|?*") != std::string::npos ||
        std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32; }))
    {
        throw std::runtime_error("Non-portable Data path: " + text(path));
    }
    const auto part = asciiFold(name.substr(0, name.find('.')));
    if (part == "con" || part == "prn" || part == "aux" || part == "nul" ||
        (part.size() == 4 && (part.starts_with("com") || part.starts_with("lpt")) &&
         part[3] >= '1' && part[3] <= '9'))
    {
        throw std::runtime_error("Reserved Windows filename: " + text(path));
    }
}

int number(std::string_view value, std::string_view option)
{
    int result = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
        throw UsageError("Expected an integer for " + std::string(option));
    return result;
}

Arguments parse(const std::vector<fs::path>& argv)
{
    Arguments opts;
    std::set<std::string> seen;
    for (std::size_t i = 1; i < argv.size(); ++i)
    {
        const auto option = text(argv[i]);
        if (option == "--help" || option == "-h")
        {
            opts.help = true;
            return opts;
        }
        if (!(option == "--input" || option == "--output" || option == "--scale" || option == "--max-size"))
            throw UsageError("Unknown option: " + option);
        if (!seen.insert(option).second || i + 1 >= argv.size())
            throw UsageError("Duplicate option or missing value: " + option);
        const auto& value = argv[++i];
        if (value.empty() || text(value).starts_with("--"))
            throw UsageError("Missing value: " + option);
        if (option == "--input")
            opts.input = value;
        else if (option == "--output")
            opts.output = value;
        else if (option == "--scale")
            opts.scale = number(text(value), option);
        else
            opts.maxSize = number(text(value), option);
    }
    if (opts.input.empty() || opts.output.empty())
        throw UsageError("--input and --output are required");
    if (opts.scale != 2 && opts.scale != 4)
        throw UsageError("--scale must be 2 or 4");
    if (opts.maxSize != 1024 && opts.maxSize != 2048 && opts.maxSize != 4096)
        throw UsageError("--max-size must be 1024, 2048, or 4096");
    return opts;
}

std::pair<fs::path, fs::path> roots(const Arguments& args)
{
    const auto sourceArg = fs::absolute(args.input).lexically_normal();
    const auto outputArg = fs::absolute(args.output).lexically_normal();
    auto clean = [](fs::path value) {
        if (value.filename().empty() && value != value.root_path())
            return value.parent_path();
        return value;
    };
    const auto sourceRaw = clean(sourceArg);
    const auto outputRaw = clean(outputArg);
    rejectLinkedAncestors(sourceRaw);
    rejectLinkedAncestors(outputRaw.parent_path());
    if (!fs::is_directory(sourceRaw))
        throw std::runtime_error("Input is not a Data directory: " + text(sourceRaw));
    if (outputRaw.filename().empty() || !fs::is_directory(outputRaw.parent_path()))
        throw std::runtime_error("Output parent directory must already exist");
    portableName(outputRaw);
    const auto source = fs::canonical(sourceRaw);
    const auto output = fs::canonical(outputRaw.parent_path()) / outputRaw.filename();
    if (nested(source, output) || nested(output, source))
        throw std::runtime_error("Input and output must be separate, non-nested trees");
    if (existsLexically(output))
        throw std::runtime_error("Output already exists; choose a fresh path: " + text(output));
    for (const auto& sibling : fs::directory_iterator(output.parent_path()))
        if (NoCase(sibling.path().filename()) == NoCase(output.filename()))
            throw std::runtime_error("Output name collides with: " + text(sibling.path()));
    return {source, output};
}

std::vector<fs::path> children(const fs::path& parent)
{
    std::map<std::string, fs::path> unique;
    for (const auto& child : fs::directory_iterator(parent))
    {
        const auto& path = child.path();
        portableName(path);
        const auto [at, inserted] = unique.emplace(NoCase(path.filename()), path);
        if (!inserted)
            throw std::runtime_error("Case-colliding paths: " + text(at->second) + " and " + text(path));
    }
    std::vector<fs::path> ordered;
    for (const auto& [name, path] : unique)
        ordered.push_back(path);
    return ordered;
}

void walk(const fs::path& source, const fs::path& path, std::vector<Entry>& entries, unsigned depth)
{
    if (depth > 256)
        throw std::runtime_error("Excessive directory nesting in Data");
    rejectLink(path);
    const auto status = fs::symlink_status(path);
    const auto relative = path.lexically_relative(source);
    if (fs::is_directory(status))
    {
        entries.push_back({relative, true, {}});
        for (const auto& child : children(path))
            walk(source, child, entries, depth + 1);
    }
    else if (fs::is_regular_file(status))
        entries.push_back({relative, false, NoCase(path.extension())});
    else
        throw std::runtime_error("Special file refused: " + text(path));
}

bool isTexture(const Entry& item)
{
    return item.extension == ".ozj" || item.extension == ".ozt";
}

std::vector<Entry> inventory(const fs::path& source)
{
    std::map<std::string, fs::path> core;
    for (const auto& child : fs::directory_iterator(source))
    {
        const auto name = NoCase(child.path().filename());
        if (std::find(Groups.begin(), Groups.end(), name) != Groups.end() &&
            !core.emplace(name, child.path()).second)
            throw std::runtime_error("Case-colliding Data category: " + name);
    }
    std::vector<Entry> assets;
    for (const auto group : Groups)
    {
        const auto position = core.find(std::string(group));
        if (position == core.end() || !fs::is_directory(fs::symlink_status(position->second)))
            throw std::runtime_error("Required Data category is missing or invalid: " + std::string(group));
        const auto start = assets.size();
        walk(source, position->second, assets, 0);
        const auto first = assets.begin() + static_cast<std::ptrdiff_t>(start);
        if (!std::any_of(first, assets.end(), [](const Entry& item) { return item.extension == ".bmd"; }) ||
            !std::any_of(first, assets.end(), isTexture))
        {
            throw std::runtime_error("Required original BMD or OZJ/OZT assets are absent in: " + text(position->second));
        }
    }
    return assets;
}

struct Staging
{
    explicit Staging(const fs::path& parent)
    {
        std::random_device entropy;
        const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int i = 0; i < 28; ++i)
        {
            auto name = ".muhd-stage-" + std::to_string(ticks) + "-" + std::to_string(entropy());
            auto candidate = parent / name;
#ifdef __linux__
            // Publish no source material before the surrounding transaction
            // completes; concurrent users must not enter a staging directory.
            const bool made = ::mkdir(candidate.c_str(), S_IRWXU) == 0;
            if (!made && errno != EEXIST)
                throw fs::filesystem_error("create private staging", candidate,
                                           std::error_code(errno, std::generic_category()));
#else
            const bool made = fs::create_directory(candidate);
#endif
            if (made)
            {
                path = std::move(candidate);
                return;
            }
        }
        throw std::runtime_error("Could not reserve a fresh staging directory");
    }

    ~Staging()
    {
        if (!published)
        {
            std::error_code error;
            fs::remove_all(path, error);
        }
    }

    Staging(const Staging&) = delete;
    Staging& operator=(const Staging&) = delete;

    void publish(const fs::path& output)
    {
#ifdef _WIN32
        // Omit MOVEFILE_REPLACE_EXISTING; never overwrite a competing destination.
        if (!MoveFileExW(path.c_str(), output.c_str(), MOVEFILE_WRITE_THROUGH))
            throw fs::filesystem_error("publish staged assets", path, output,
                                       std::error_code(static_cast<int>(GetLastError()), std::system_category()));
#elif defined(__linux__) && defined(SYS_renameat2)
        constexpr unsigned RenameNoReplace = 1; // Linux RENAME_NOREPLACE
        if (::syscall(SYS_renameat2, AT_FDCWD, path.c_str(), AT_FDCWD, output.c_str(), RenameNoReplace) != 0)
            throw fs::filesystem_error("publish staged assets", path, output,
                                       std::error_code(errno, std::generic_category()));
#elif defined(__APPLE__)
        if (::renamex_np(path.c_str(), output.c_str(), RENAME_EXCL) != 0)
            throw fs::filesystem_error("publish staged assets", path, output,
                                       std::error_code(errno, std::generic_category()));
#else
        throw std::runtime_error("This platform lacks an atomic no-overwrite directory publish");
#endif
        published = true;
    }

    fs::path path;
    bool published = false;
};

std::vector<std::uint8_t> readBytes(const fs::path& path, std::uintmax_t maximum)
{
    rejectLink(path);
    const auto amount = fs::file_size(path);
    if (amount == 0 || amount > maximum)
        throw std::runtime_error("Asset is empty or exceeds bounds: " + text(path));
    std::ifstream file(path, std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(amount));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())) ||
        file.peek() != std::char_traits<char>::eof() || file.bad())
    {
        throw std::runtime_error("Cannot read stable asset bytes: " + text(path));
    }
    return bytes;
}

void writeBytes(const fs::path& path, const std::vector<std::uint8_t>& bytes)
{
    if (bytes.empty())
        throw std::runtime_error("Native baker returned empty bytes");
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    file.close();
    if (!file)
        throw std::runtime_error("Could not write: " + text(path));
}
struct ImageSize
{
    int width = 0;
    int height = 0;
    std::uint64_t pixels() const { return static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height); }
};

ImageSize dimensions(const std::vector<std::uint8_t>& bytes, const bool jpeg)
{
    ImageSize result{};
    if (jpeg)
    {
        if (bytes.size() <= 24 || bytes.size() - 24 > std::numeric_limits<unsigned long>::max())
            throw std::runtime_error("Invalid OZJ bytes for counting source/output texels");
        const auto jpegHandle = tjInitDecompress();
        if (!jpegHandle)
            throw std::runtime_error("Unable to initialize TurboJPEG");
        int sampling = 0, colorspace = 0;
        const int failed = tjDecompressHeader3(jpegHandle, bytes.data() + 24,
                                                static_cast<unsigned long>(bytes.size() - 24),
                                                &result.width, &result.height, &sampling, &colorspace);
        tjDestroy(jpegHandle);
        if (failed)
            throw std::runtime_error("Invalid OZJ JPEG header");
    }
    else
    {
        if (bytes.size() < 22)
            throw std::runtime_error("Invalid OZT header");
        result.width = bytes[16] | (static_cast<int>(bytes[17]) << 8);
        result.height = bytes[18] | (static_cast<int>(bytes[19]) << 8);
    }
    if (result.width <= 0 || result.height <= 0 || result.width > 4096 || result.height > 4096)
        throw std::runtime_error("Invalid source/output texture dimensions");
    return result;
}

struct Statistics
{
    std::array<std::uint64_t, 3> modelGroups{};
    std::array<std::uint64_t, 3> textureGroups{};
    std::uint64_t models = 0;
    std::uint64_t changedModels = 0;
    std::uint64_t textures = 0;
    std::uint64_t changedTextures = 0;
    std::uint64_t unchangedTextures = 0;
    std::uint64_t otherFiles = 0;
    std::uint64_t priorTexels = 0;
    std::uint64_t newTexels = 0;
    std::uint64_t doubled = 0;
    std::uint64_t quadrupled = 0;

    void print(const fs::path& output, const Arguments& opts) const
    {
        std::cout << "Published: " << text(output) << "\n"
                  << "BMD models: " << models << "; changed: " << changedModels << "\n"
                  << "Textures: " << textures << "; changed: " << changedTextures
                  << "; unchanged: " << unchangedTextures << "\n"
                  << "Resolution scale: " << doubled << " at 2x, " << quadrupled << " at 4x\n"
                  << "Total texels: " << priorTexels << " -> " << newTexels << "\n"
                  << "Unmodified companion files: " << otherFiles << "\n"
                  << "Requested scale " << opts.scale << "x, padded texture ceiling " << opts.maxSize << "\n";
        for (std::size_t i = 0; i < Groups.size(); ++i)
            std::cout << Groups[i] << ": " << modelGroups[i] << " BMD, " << textureGroups[i] << " textures\n";
    }
};

int potSize(int value)
{
    int result = 1;
    while (result < value)
        result *= 2;
    return result;
}

void bake(const Arguments& opts)
{
    const auto [source, output] = roots(opts);
    const auto manifest = inventory(source);
    std::vector<std::uint8_t> skeleton;
    for (const auto& asset : manifest)
        if (!asset.directory && NoCase(asset.relative) == "player/player.bmd")
        {
            skeleton = readBytes(source / asset.relative, MaxBmdBytes);
            break;
        }

    Staging staged(output.parent_path());
    Statistics stats;
    for (const auto& asset : manifest)
    {
        const auto from = source / asset.relative;
        const auto target = staged.path / asset.relative;
        const auto relative = text(asset.relative);
        try
        {
            if (asset.directory)
            {
                if (!fs::create_directory(target))
                    throw std::runtime_error("Could not create directory in stage");
                continue;
            }
            const auto name = NoCase(*asset.relative.begin());
            const auto group = static_cast<std::size_t>(std::find(Groups.begin(), Groups.end(), name) - Groups.begin());
            if (asset.extension == ".bmd")
            {
                const auto bytes = readBytes(from, MaxBmdBytes);
                std::vector<std::uint8_t> rebuilt;
                std::string error;
                if (!mu::hd::RemasterBmd(bytes, relative, skeleton, rebuilt, error))
                    throw std::runtime_error("BMD conversion refused: " + error);
                writeBytes(target, rebuilt);
                ++stats.models;
                ++stats.modelGroups.at(group);
                if (rebuilt != bytes)
                    ++stats.changedModels;
            }
            else if (isTexture(asset))
            {
                const auto bytes = readBytes(from, MaxTextureBytes);
                std::vector<std::uint8_t> rebuilt;
                std::string error;
                if (!mu::hd::RemasterTexture(bytes, relative, opts.scale, opts.maxSize, rebuilt, error))
                    throw std::runtime_error("Texture conversion refused: " + error);
                const bool jpeg = asset.extension == ".ozj";
                const auto before = dimensions(bytes, jpeg), after = dimensions(rebuilt, jpeg);
                const auto scale = after.width / before.width;
                if ((scale != 1 && scale != 2 && scale != 4) || scale > opts.scale ||
                    before.width * scale != after.width || before.height * scale != after.height ||
                    potSize(after.width) > opts.maxSize || potSize(after.height) > opts.maxSize)
                    throw std::runtime_error("Baked texture does not match original UV padding and requested scale");
                if ((scale == 1) != (bytes == rebuilt))
                    throw std::runtime_error("Baked byte change does not match effective texture scale");
                writeBytes(target, rebuilt);
                ++stats.textures;
                ++stats.textureGroups.at(group);
                stats.changedTextures += scale > 1;
                stats.unchangedTextures += scale == 1;
                stats.priorTexels += before.pixels();
                stats.newTexels += after.pixels();
                stats.doubled += scale == 2;
                stats.quadrupled += scale == 4;
            }
            else
            {
                rejectLink(from);
                if (!fs::is_regular_file(fs::symlink_status(from)) || !fs::copy_file(from, target))
                    throw std::runtime_error("Could not preserve companion file");
                ++stats.otherFiles;
            }
        }
        catch (const std::exception& e)
        {
            throw std::runtime_error(relative + ": " + e.what());
        }
    }
    staged.publish(output);
    stats.print(output, opts);
}

int run(const std::vector<fs::path>& args)
{
    constexpr auto Usage =
        "Usage: MuHDRemaster --input <Data> --output <fresh Out> [--scale 4] [--max-size 4096]\n"
        "Exports Player, Monster and NPC trees (including unmodified companions).\n"
        "Does not modify source files or open a graphics context.\n";
    try
    {
        const auto opts = parse(args);
        if (opts.help)
            std::cout << Usage;
        else
            bake(opts);
        return 0;
    }
    catch (const UsageError& e)
    {
        std::cerr << e.what() << "\n" << Usage;
        return 2;
    }
    catch (const std::exception& e)
    {
        std::cerr << "MuHDRemaster: no output was published: " << e.what() << "\n";
        return 1;
    }
}
}

#ifdef _WIN32
int wmain(int argc, wchar_t* argv[])
#else
int main(int argc, char* argv[])
#endif
{
    std::vector<fs::path> args;
    for (int i = 0; i < argc; ++i)
        args.emplace_back(argv[i]);
    return run(args);
}
