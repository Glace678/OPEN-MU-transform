// Regression tests for the non-Windows WinFileFind.h shim: verifies standalone
// header compilation (including WinFile.h for FILE_ATTRIBUTE_NORMAL) and Win32
// case-insensitive wildcard matching with literal bracket handling.
#include <doctest.h>

// Intentionally include WinFileFind.h before any other Core/Platform header
// (especially WinFile.h) to verify standalone compilation.
#include "Core/Platform/WinFileFind.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
class TemporaryDirectory
{
public:
    TemporaryDirectory()
    {
        auto pattern = (std::filesystem::temp_directory_path() / "openmu-winfilefind-XXXXXX").string();
        const auto* created = mkdtemp(pattern.data());
        if (created == nullptr)
            throw std::runtime_error("Could not create temporary directory for WinFileFind tests");
        m_directory = created;
    }

    ~TemporaryDirectory()
    {
        std::error_code ignored;
        std::filesystem::remove_all(m_directory, ignored);
    }

    void CreateEmptyFile(const std::string& fileName) const
    {
        std::ofstream file(m_directory / fileName, std::ios::binary);
        if (!file.good())
            throw std::runtime_error("Could not create temporary test file: " + fileName);
    }

    void CreateSubdirectory(const std::string& dirName) const
    {
        std::filesystem::create_directory(m_directory / dirName);
    }

    std::wstring Pattern(const std::wstring& fileWildcard) const
    {
        return (m_directory / fileWildcard).wstring();
    }

private:
    std::filesystem::path m_directory;
};

std::vector<std::wstring> CollectMatches(const std::wstring& pattern)
{
    std::vector<std::wstring> matches;
    WIN32_FIND_DATAW          findData{};
    HANDLE                    handle = FindFirstFileW(pattern.c_str(), &findData);
    if (handle == INVALID_HANDLE_VALUE)
        return matches;

    do
    {
        matches.emplace_back(findData.cFileName);
    } while (FindNextFileW(handle, &findData));

    FindClose(handle);
    std::sort(matches.begin(), matches.end());
    return matches;
}
}

TEST_CASE("MatchWin32Wildcard handles case-insensitivity, literal brackets, wildcards, and edge cases")
{
    CHECK_FALSE(mu_detail::MatchWin32Wildcard(nullptr, "Item.bmd"));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("Item.bmd", nullptr));

    CHECK(mu_detail::MatchWin32Wildcard("", ""));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("", "a"));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("a", ""));
    CHECK(mu_detail::MatchWin32Wildcard("*", ""));
    CHECK(mu_detail::MatchWin32Wildcard("***", ""));
    CHECK(mu_detail::MatchWin32Wildcard("item.bmd*", "Item.BMD"));

    // Mixed-case matching
    CHECK(mu_detail::MatchWin32Wildcard("item.bmd_n*.BAK", "Item.bmd_N20260101.bak"));
    CHECK(mu_detail::MatchWin32Wildcard("ITEM.BMD_N*.bak", "item.bmd_n99.BAK"));

    // Literal square brackets and backslashes (not POSIX character classes or escapes)
    CHECK(mu_detail::MatchWin32Wildcard("Item[1].bmd_N*.bak", "Item[1].bmd_N01.bak"));
    CHECK(mu_detail::MatchWin32Wildcard("item[1].bmd_n*.BAK", "Item[1].bmd_N02.bak"));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("Item[1].bmd_N*.bak", "Item1.bmd_N01.bak"));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("a[0-9]b", "a5b"));
    CHECK(mu_detail::MatchWin32Wildcard("a[0-9]b", "a[0-9]b"));
    CHECK(mu_detail::MatchWin32Wildcard("a\\b", "a\\b"));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("a\\b", "ab"));

    // Single-character '?' wildcard
    CHECK(mu_detail::MatchWin32Wildcard("Item?.bmd", "Item1.bmd"));
    CHECK(mu_detail::MatchWin32Wildcard("Item?.bmd", "itemA.BMD"));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("Item?.bmd", "Item.bmd"));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("Item?.bmd", "Item12.bmd"));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("?", ""));

    // Multiple '*' backtracking and consecutive '*' collapsing
    CHECK(mu_detail::MatchWin32Wildcard("a*b*c", "abxbyc"));
    CHECK(mu_detail::MatchWin32Wildcard("*ab*cd*", "xaxabxcccdy"));
    CHECK(mu_detail::MatchWin32Wildcard("a***b***c", "abc"));
    CHECK_FALSE(mu_detail::MatchWin32Wildcard("a*a*a*a*a*b", "aaaaaaaaaaaaaaaaaaaa"));
}

TEST_CASE("FindFirstFileW matches mixed-case patterns and excludes non-matching files")
{
    TemporaryDirectory dir;
    dir.CreateEmptyFile("Item.bmd_N20260101.bak");
    dir.CreateEmptyFile("item.BMD_n20260102.BAK");
    dir.CreateEmptyFile("Item.bmd_N20260103.txt");
    dir.CreateEmptyFile("Other.bmd_N20260104.bak");

    const auto matches = CollectMatches(dir.Pattern(L"item.bmd_n*.BAK"));
    const std::vector<std::wstring> expected = {
        L"Item.bmd_N20260101.bak",
        L"item.BMD_n20260102.BAK",
    };
    CHECK(matches == expected);
}

TEST_CASE("FindFirstFileW treats brackets as literal characters")
{
    TemporaryDirectory dir;
    dir.CreateEmptyFile("Item[1].bmd_N01.bak");
    dir.CreateEmptyFile("item[1].BMD_n02.BAK");
    dir.CreateEmptyFile("Item1.bmd_N01.bak");
    dir.CreateEmptyFile("Item[2].bmd_N01.bak");

    const auto matches = CollectMatches(dir.Pattern(L"Item[1].bmd_N*.bak"));
    const std::vector<std::wstring> expected = {
        L"Item[1].bmd_N01.bak",
        L"item[1].BMD_n02.BAK",
    };
    CHECK(matches == expected);
}

TEST_CASE("FindFirstFileW supports ? wildcards, multiple * backtracking, and file attributes")
{
    TemporaryDirectory dir;
    dir.CreateEmptyFile("Slot1_alpha_beta_end.dat");
    dir.CreateEmptyFile("Slot2_alpha_mid_beta_end.dat");
    dir.CreateEmptyFile("Slot10_alpha_beta_end.dat");
    dir.CreateEmptyFile("Slot3_alpha_gamma_end.dat");
    dir.CreateSubdirectory("SubDir");

    const auto matches = CollectMatches(dir.Pattern(L"slot?_*alpha*beta*.DAT"));
    const std::vector<std::wstring> expected = {
        L"Slot1_alpha_beta_end.dat",
        L"Slot2_alpha_mid_beta_end.dat",
    };
    CHECK(matches == expected);

    // Verify FILE_ATTRIBUTE_NORMAL and FILE_ATTRIBUTE_DIRECTORY are populated and '.'/'..' are skipped.
    WIN32_FIND_DATAW findData{};
    HANDLE           handle = FindFirstFileW(dir.Pattern(L"*").c_str(), &findData);
    REQUIRE(handle != INVALID_HANDLE_VALUE);
    bool sawFile = false;
    bool sawDir  = false;
    do
    {
        const std::wstring name(findData.cFileName);
        CHECK(name != L".");
        CHECK(name != L"..");
        if (name == L"SubDir")
        {
            CHECK(findData.dwFileAttributes == FILE_ATTRIBUTE_DIRECTORY);
            sawDir = true;
        }
        else if (name == L"Slot1_alpha_beta_end.dat")
        {
            CHECK(findData.dwFileAttributes == FILE_ATTRIBUTE_NORMAL);
            sawFile = true;
        }
    } while (FindNextFileW(handle, &findData));
    FindClose(handle);

    CHECK(sawFile);
    CHECK(sawDir);
}
