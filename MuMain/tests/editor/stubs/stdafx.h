// Responsibility: Isolated precompiled-header stub for compiling real editor exporter TUs.
// Entry: Included first by ItemDataExportAsCSV.cpp, SkillDataExportAsCSV.cpp, and S6E3 exporters.
// Invariant: All stdlib headers are included before defining stdio hook macros.
#pragma once

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

#include "Core/Platform/WinCompat.h"
#include "Core/Platform/WinNls.h"
#include "EditorIoHooks.h"

#ifdef MU_EDITOR_IO_TEST_HOOKS
#define _wfopen EditorTestIo::Wfopen
#define fprintf EditorTestIo::Fprintf
#define ferror  EditorTestIo::Ferror
#define fclose  EditorTestIo::Fclose
#endif
