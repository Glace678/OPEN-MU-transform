// Headless regression tests for non-Windows MessageBoxW Win32 flag decoding.
// Entry points: doctest TEST_CASEs exercising mu_detail::DecodeMessageBoxIconFlags
// and mu_detail::IsMessageBoxYesNo in Core/Platform/WinUser.cpp without spawning
// GUI dialogs. Invariants: 4-bit Win32 icon and button nibbles are masked with
// MB_ICONMASK and MB_TYPEMASK before classification.
#include <doctest.h>

#include "Core/Platform/WinUser.h"

#include <SDL3/SDL.h>

namespace
{
constexpr UINT kRetryCancelButtonStyle      = 0x00000005;  // Win32 MB_RETRYCANCEL
constexpr UINT kCancelTryContinueStyle      = 0x00000006;  // Win32 MB_CANCELTRYCONTINUE
constexpr UINT kUnknownLowNibbleButtonStyle = 0x00000007;
constexpr UINT kQuestionIconStyle           = 0x00000020;  // Win32 MB_ICONQUESTION
constexpr UINT kInformationIconStyle        = 0x00000040;  // Win32 MB_ICONINFORMATION
constexpr UINT kUnknownHighIconStyle        = 0x00000070;
constexpr UINT kDefaultButtonAndModality    = 0x00001100;  // MB_DEFBUTTON2 | MB_SYSTEMMODAL
}  // namespace

TEST_CASE("MessageBoxW icon nibble decoding maps warning, error, stop, and info accurately")
{
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_OK | MB_ICONEXCLAMATION) == SDL_MESSAGEBOX_WARNING);
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_OK | MB_ICONERROR) == SDL_MESSAGEBOX_ERROR);
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_OK | MB_ICONSTOP) == SDL_MESSAGEBOX_ERROR);
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_OK) == SDL_MESSAGEBOX_INFORMATION);
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_YESNO | MB_ICONEXCLAMATION) == SDL_MESSAGEBOX_WARNING);
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_YESNO | MB_ICONERROR) == SDL_MESSAGEBOX_ERROR);
}

TEST_CASE("MessageBoxW icon nibble decoding falls back to information for unrecognized icon values")
{
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_OK | kQuestionIconStyle) == SDL_MESSAGEBOX_INFORMATION);
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_OK | kInformationIconStyle) == SDL_MESSAGEBOX_INFORMATION);
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_OK | kUnknownHighIconStyle) == SDL_MESSAGEBOX_INFORMATION);
    CHECK(mu_detail::DecodeMessageBoxIconFlags(MB_OK | MB_ICONEXCLAMATION | kDefaultButtonAndModality) ==
          SDL_MESSAGEBOX_WARNING);
}

TEST_CASE("MessageBoxW button nibble decoding matches MB_YESNO only when low nibble equals MB_YESNO")
{
    CHECK_FALSE(mu_detail::IsMessageBoxYesNo(MB_OK));
    CHECK_FALSE(mu_detail::IsMessageBoxYesNo(MB_OK | MB_ICONEXCLAMATION));
    CHECK(mu_detail::IsMessageBoxYesNo(MB_YESNO));
    CHECK(mu_detail::IsMessageBoxYesNo(MB_YESNO | MB_ICONEXCLAMATION));
    CHECK(mu_detail::IsMessageBoxYesNo(MB_YESNO | MB_ICONERROR | kDefaultButtonAndModality));

    // Composite low-nibble button styles sharing bit 0x04 must not trigger Yes/No.
    CHECK_FALSE(mu_detail::IsMessageBoxYesNo(kRetryCancelButtonStyle));
    CHECK_FALSE(mu_detail::IsMessageBoxYesNo(kRetryCancelButtonStyle | MB_ICONEXCLAMATION));
    CHECK_FALSE(mu_detail::IsMessageBoxYesNo(kCancelTryContinueStyle));
    CHECK_FALSE(mu_detail::IsMessageBoxYesNo(kUnknownLowNibbleButtonStyle));
}
