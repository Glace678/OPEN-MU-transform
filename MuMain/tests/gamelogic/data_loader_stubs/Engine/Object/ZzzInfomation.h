// 职责：为无头加载器测试声明 BuxConvert 与 GenerateCheckSum2。
#pragma once

#include "Core/Platform/WinCompat.h"

void  BuxConvert(BYTE* Buffer, int Size);
DWORD GenerateCheckSum2(const BYTE* pbyBuffer, int dwSize, WORD wKey);
