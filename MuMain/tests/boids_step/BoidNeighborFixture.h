// 职责：允许布料混合基准复用真实的 200 体相邻转向场景。
// 不变量：每刻无分配、按槽更新，旧新路径使用相同的输入。
#pragma once

void* CreateBoidBenchmarkFixture();
void ResetBoidBenchmarkFixture(void* fixture);
void StepBoidBenchmarkFixture(void* fixture, bool legacy, float frameScale = 1.f);
void DestroyBoidBenchmarkFixture(void* fixture);
