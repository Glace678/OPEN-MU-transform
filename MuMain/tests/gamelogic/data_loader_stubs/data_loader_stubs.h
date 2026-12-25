// 职责：暴露无头加载器测试夹具的可控状态与错误记录。
// 入口：ItemSkillLoaderTests.cpp 调用 ResetDataLoaderTestState() 与状态检查。
// 协作者：data_loader_stubs.cpp、ItemDataLoader.cpp、SkillDataLoader.cpp。
// 不变量：每次测试前重置错误记录与注入开关，避免用例间串扰。
#pragma once

#include "Core/Platform/WinCompat.h"

#include <string>
#include <vector>

struct DataLoaderTestState
{
    std::vector<std::wstring> errorMessages;
    std::vector<std::string>  editorLogs;
    bool                      forceReadBufferFailure = false;
    bool                      forceChecksumMismatch  = false;
};

DataLoaderTestState& GetDataLoaderTestState();
void                 ResetDataLoaderTestState();
