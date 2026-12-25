// 职责：为 ItemDataLoader/SkillDataLoader/DataHandler 单元测试提供最小无头预编译头。
// 入口：通过 CMake BEFORE include 路径供生产 .cpp 在无 SDL/OpenGL 环境下编译。
// 协作者：data_loader_stubs.h、DataFileIO.h、ItemTypes.h、SystemLimits.h。
// 不变量：不修改任何线格式结构定义或 MAX_ITEM / MAX_SKILLS 常量。
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "Core/Platform/WinCompat.h"
#include "GameLogic/Items/ItemTypes.h"
#include "GameLogic/SystemLimits.h"
#include "Data/Translation/MultiLanguage.h"
#include "Data/GameData/ItemData/ItemStructs.h"
#include "Data/GameData/SkillData/SkillStructs.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <string>

#ifndef _WIN32
inline FILE* _wfopen(const wchar_t* path, const wchar_t* mode)
{
    if (path == nullptr || mode == nullptr)
    {
        return nullptr;
    }
    std::string narrowMode;
    for (const wchar_t* p = mode; *p != L'\0'; ++p)
    {
        narrowMode.push_back(static_cast<char>(*p));
    }
    const std::filesystem::path fsPath(path);
    return std::fopen(fsPath.string().c_str(), narrowMode.c_str());
}
#endif
