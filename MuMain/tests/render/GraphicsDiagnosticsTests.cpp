// Null-context regression test for Render::Diagnostics::WriteGraphics.
// Verifies glGetString null-guards and glGetIntegerv zero-initialization against real OpenGL.
#include "stdafx.h"
#include "Core/Utilities/Log/ErrorReport.h"
#include "Render/RHI/GraphicsDiagnostics.h"
#include "Render/RHI/RHI.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <doctest.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace RHI
{
const Caps& GetCaps()
{
    static const Caps kDefaultCaps{};
    return kDefaultCaps;
}
}  // namespace RHI

namespace
{
std::filesystem::path MakeTemporaryDirectory()
{
    auto name = (std::filesystem::temp_directory_path() / "mu-gfx-diag-XXXXXX").string();
    if (!mkdtemp(name.data()))
    {
        throw std::system_error(errno, std::generic_category(), "mkdtemp");
    }
    return std::filesystem::path(name);
}

struct ScopedTempWorkingDir
{
    std::filesystem::path originalDir;
    std::filesystem::path tempDir;

    ScopedTempWorkingDir()
        : originalDir(std::filesystem::current_path())
        , tempDir(MakeTemporaryDirectory())
    {
        std::filesystem::current_path(tempDir);
    }

    ~ScopedTempWorkingDir()
    {
        std::error_code ignored;
        std::filesystem::current_path(originalDir, ignored);
        std::filesystem::remove_all(tempDir, ignored);
    }
};

// Fill stack bytes with non-zero sentinels before calling WriteGraphics so any
// uninitialized GLint query buffer would surface deterministic non-zero garbage.
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
void DirtyStackFrame()
{
    volatile unsigned char sentinelBytes[256];
    for (size_t i = 0; i < sizeof(sentinelBytes); ++i)
    {
        sentinelBytes[i] = 0x5A;
    }
}

std::string ReadAllText(const std::filesystem::path& filePath)
{
    std::ifstream input(filePath, std::ios::binary);
    REQUIRE(input.is_open());
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

std::vector<std::string> SplitLines(const std::string& content)
{
    std::vector<std::string> lines;
    std::istringstream stream(content);
    std::string line;
    while (std::getline(stream, line))
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}
}  // namespace

TEST_CASE("WriteGraphics handles null GL context without UB or stack garbage")
{
    ScopedTempWorkingDir tempDir;
    const std::filesystem::path logPath = tempDir.tempDir / "graphics_diag.log";

    {
        CErrorReport report;
        report.Create(logPath.wstring().c_str());
        DirtyStackFrame();
        Render::Diagnostics::WriteGraphics(report);
        report.Destroy();
    }

    const std::string output = ReadAllText(logPath);
    REQUIRE_FALSE(output.empty());
    CHECK(output.find("(null)") == std::string::npos);

    const std::vector<std::string> lines = SplitLines(output);
    REQUIRE(lines.size() == 14);
    CHECK(lines[0] == "<OpenGL information>");
    CHECK(lines[1] == "Vendor\t\t: <unavailable>");
    CHECK(lines[2] == "Render\t\t: <unavailable>");
    CHECK(lines[3] == "OpenGL version\t: <unavailable>");
    CHECK(lines[4] == "Max Texture size\t: 0 x 0");
    CHECK(lines[5] == "Max Viewport size\t: 0 x 0");
    CHECK(lines[6] == "Max Vertex Uniform Blocks\t: 0");
    CHECK(lines[7] == "GL context\t: 0.0");
    CHECK(lines[8] == "Caps.bufferStorage\t: 0");
    CHECK(lines[9] == "Caps.vertexAttribBinding\t: 0");
    CHECK(lines[10] == "Caps.programBinary\t: 0");
    CHECK(lines[11] == "Caps.timerQuery\t: 0");
    CHECK(lines[12] == "Caps.uboOffsetAlignment\t: 256");
    CHECK(lines[13] == "Caps.maxUniformBlockSize\t: 16384");
}
