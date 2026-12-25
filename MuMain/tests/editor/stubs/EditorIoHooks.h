// Responsibility: Controllable stdio/DataFileIO fault-injection hooks for editor export tests.
// Entry: Used by stubs/stdafx.h (macros for exporter TUs) and EditorSafetyTests.cpp.
// Invariant: Fclose always closes the underlying FILE* even when simulating flush failure.
#pragma once

#include <cstdarg>
#include <cstdio>
#include <string>

namespace EditorTestIo
{
struct HookState
{
    bool        failOpen           = false;
    int         failFprintfOnCall  = 0;  // 1-based call index to fail; 0 disables
    bool        forceFerror        = false;
    bool        forceFcloseFailure = false;
    bool        failWriteBuffer    = false;
    int         openCalls          = 0;
    int         fprintfCalls       = 0;
    int         closeCalls         = 0;
    int         writeBufferCalls   = 0;
    std::string lastLogMessage;
};

HookState& State();
void       Reset();

FILE* Wfopen(const wchar_t* path, const wchar_t* mode);
int   Fprintf(FILE* fp, const char* fmt, ...);
int   Ferror(FILE* fp);
int   Fclose(FILE* fp);
}  // namespace EditorTestIo
