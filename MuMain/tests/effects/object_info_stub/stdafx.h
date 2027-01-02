// 职责：为独立编译 Engine/Object/w_ObjectInfo.cpp 提供最小跨平台类型桩。
// 入口：由 test_object_info_lifecycle 经由私有 include 路径前置引入。
// 协作者：Core/Math/ZzzMathLib.h、GameLogic/Buffs/w_Buff.h、Engine/Object/w_ObjectInfo.cpp。
// 不变量：仅声明与主客户端等价的标量/向量/Buff 别名，不引入平台 GUI 或渲染依赖。
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <list>
#include <map>
#include <memory>

#ifndef IN
#define IN
#endif

#ifndef OUT
#define OUT
#endif

#ifndef MAX_TEXT_LENGTH
#define MAX_TEXT_LENGTH 256
#endif

using BYTE  = std::uint8_t;
using WORD  = std::uint16_t;
using DWORD = std::uint32_t;
using BOOL  = int;

using vec_t   = float;
using vec3_t  = vec_t[3];
using vec4_t  = vec_t[4];
using vec34_t = vec_t[3][4];

enum eBuffState
{
    eBuffNone = 0,
    eBuffTestA = 1,
    eBuffTestB = 2,
};

using BuffStateMap = std::map<eBuffState, DWORD>;

inline void IdentityMatrix(vec34_t& matrix)
{
    std::memset(matrix, 0, sizeof(vec34_t));
    matrix[0][0] = 1.0f;
    matrix[1][1] = 1.0f;
    matrix[2][2] = 1.0f;
}

inline void IdentityVector3D(vec3_t& v)
{
    v[0] = 0.0f;
    v[1] = 0.0f;
    v[2] = 0.0f;
}
