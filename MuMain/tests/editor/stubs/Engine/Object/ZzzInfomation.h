// Responsibility: Minimal ZzzInfomation.h stub declaring BuxConvert for exporter tests.
// Entry: Included by exporter TUs via target-local stubs/.
// Invariant: Keeps exporter tests independent of full engine globals.
#pragma once

#include "Core/Platform/WinCompat.h"

void BuxConvert(BYTE* buffer, int size);
