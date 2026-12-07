// 职责：提供合成角色、模型与头less图形场景。
// 入口：OpenFrame 与 SetupPools。
// 上游：原生无资产测试。
// 下游：真实客户端绘制与固定步入口。
// 不变量：业务状态与渲染缓存分开检查。
#pragma once
#include "stdafx.h"
namespace FXFixture
{
constexpr int Width = 96;
bool          OpenFrame();
void          CloseFrame();
void          SetupPools();
int           Timeline(int rate);
bool          DrawAndCheck();
bool          CheckPassCounts();
}
