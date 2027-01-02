// Minimal test-only ErrorReport stub for compiling PlanarShadowShader.cpp in isolation.
#pragma once

struct StubErrorReport
{
    template <typename... Args>
    void Write(const wchar_t*, Args&&...)
    {
    }
};

inline StubErrorReport g_ErrorReport;
