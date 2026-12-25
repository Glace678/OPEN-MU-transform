// Responsibility: Host-side unit tests for NativeAOT client library name and dlopen candidate resolution.
// Entry: doctest TEST_CASEs registered under client_library_resolver_tests.
// Collaborators: Exercises Dotnet/ClientLibraryResolver.h across all 6 target platforms.
// Invariants: Verifies iOS @rpath -> Frameworks -> bare order and zero regressions on other platforms.
#include "doctest.h"

#include "Dotnet/ClientLibraryResolver.h"

#include <string>
#include <vector>

using DotNetBridge::BuildClientLibraryCandidates;
using DotNetBridge::ClientLibraryPlatform;
using DotNetBridge::GetClientLibraryFileName;

TEST_CASE("ClientLibraryResolver resolves platform library filenames")
{
    CHECK(std::string(GetClientLibraryFileName(ClientLibraryPlatform::iOS)) ==
          "libMUnique.Client.Library.dylib");
    CHECK(std::string(GetClientLibraryFileName(ClientLibraryPlatform::macOS)) ==
          "MUnique.Client.Library.dylib");
    CHECK(std::string(GetClientLibraryFileName(ClientLibraryPlatform::Linux)) ==
          "MUnique.Client.Library.so");
    CHECK(std::string(GetClientLibraryFileName(ClientLibraryPlatform::Android)) ==
          "libMUnique.Client.Library.so");
    CHECK(std::string(GetClientLibraryFileName(ClientLibraryPlatform::HarmonyOS)) ==
          "libMUnique.Client.Library.so");
    CHECK(std::string(GetClientLibraryFileName(ClientLibraryPlatform::Windows)) ==
          "MUnique.Client.Library.dll");
}

TEST_CASE("ClientLibraryResolver builds iOS rpath and Frameworks search order")
{
    const auto withExecPath = BuildClientLibraryCandidates(
        ClientLibraryPlatform::iOS,
        "/private/var/containers/Bundle/Application/UUID/OpenMU-Game.app/OpenMU-Game");
    REQUIRE(withExecPath.size() == 3);
    CHECK(withExecPath[0] == "@rpath/libMUnique.Client.Library.dylib");
    CHECK(withExecPath[1] ==
          "/private/var/containers/Bundle/Application/UUID/OpenMU-Game.app/Frameworks/"
          "libMUnique.Client.Library.dylib");
    CHECK(withExecPath[2] == "libMUnique.Client.Library.dylib");

    const auto withoutSlash = BuildClientLibraryCandidates(ClientLibraryPlatform::iOS, "OpenMU-Game");
    REQUIRE(withoutSlash.size() == 2);
    CHECK(withoutSlash[0] == "@rpath/libMUnique.Client.Library.dylib");
    CHECK(withoutSlash[1] == "libMUnique.Client.Library.dylib");
}

TEST_CASE("ClientLibraryResolver preserves macOS, Linux, Android, HarmonyOS, and Windows search order")
{
    const auto macCandidates = BuildClientLibraryCandidates(
        ClientLibraryPlatform::macOS, "/Applications/OpenMU.app/Contents/MacOS/Main");
    CHECK(macCandidates == std::vector<std::string>{
        "/Applications/OpenMU.app/Contents/MacOS/MUnique.Client.Library.dylib",
        "MUnique.Client.Library.dylib",
    });

    const auto linuxCandidates = BuildClientLibraryCandidates(
        ClientLibraryPlatform::Linux, "/opt/openmu/bin/Main");
    CHECK(linuxCandidates == std::vector<std::string>{
        "/opt/openmu/bin/MUnique.Client.Library.so",
        "MUnique.Client.Library.so",
    });

    const auto androidCandidates = BuildClientLibraryCandidates(
        ClientLibraryPlatform::Android, "/data/app/lib/arm64/libmain.so");
    CHECK(androidCandidates == std::vector<std::string>{
        "/data/app/lib/arm64/libMUnique.Client.Library.so",
        "libMUnique.Client.Library.so",
    });

    const auto ohosCandidates = BuildClientLibraryCandidates(
        ClientLibraryPlatform::HarmonyOS, "/data/storage/el1/bundle/libs/arm64/libmain.so");
    CHECK(ohosCandidates == std::vector<std::string>{
        "/data/storage/el1/bundle/libs/arm64/libMUnique.Client.Library.so",
        "libMUnique.Client.Library.so",
    });

    const auto windowsCandidates = BuildClientLibraryCandidates(
        ClientLibraryPlatform::Windows, "C:/OpenMU/Main.exe");
    CHECK(windowsCandidates == std::vector<std::string>{"MUnique.Client.Library.dll"});

    const auto emptyExecPath = BuildClientLibraryCandidates(ClientLibraryPlatform::Linux, "");
    CHECK(emptyExecPath == std::vector<std::string>{"MUnique.Client.Library.so"});
}
