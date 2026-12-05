// 职责：为历史 SMD/配置加载器读取数字、名称和标点。
// 入口：GetToken；SMDFile 由调用者打开和关闭。
// 上游：模型导入、物品脚本和地图配置。
// 下游：ReadScript.cpp 实现字符扫描。
// 不变量：历史调用点的缓冲和读取游标互不共享，保留原截断及推回行为。
#pragma once

#include <cstdio>

enum SMDToken
{
    NAME,
    NUMBER,
    END,
    COMMAND   = '#',
    LBRACKET  = '{',
    RBRACKET  = '}',
    COMMA     = ',',
    SEMICOLON = ';',
    SMD_ERROR
};

namespace Core::Script
{
SMDToken ReadToken(std::FILE* file, float& number, char (&text)[256], SMDToken& token);
}

// Keep independent state for each translation unit that uses the legacy interface.
[[maybe_unused]] static std::FILE* SMDFile;
[[maybe_unused]] static float TokenNumber;
[[maybe_unused]] static char TokenString[256];
[[maybe_unused]] static SMDToken CurrentToken;

[[maybe_unused]] static SMDToken GetToken()
{
    return Core::Script::ReadToken(SMDFile, TokenNumber, TokenString, CurrentToken);
}
