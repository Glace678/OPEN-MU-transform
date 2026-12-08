# 最终验收记录

本次使用同一隔离工作树，Release、CMake + Ninja，资产经 PrepareAssets.cmake 准备；原生客户端两次均完整链接 src/Main。Linux 无实体显示器，真实纹理测试用 SDL offscreen 及 Mesa 软件 OpenGL。两套配置均使用已有的 NativeAOT 客户端桥接库；这里不把它计作从零重编未修改的桥接库。编辑器开启的环境使用 IMGUI_DISABLE_SSE 编译定义。

| 实跑项目 | 结果 |
|---|---|
| Linux，编辑器关闭，完整构建和 CTest | **354/354，0 失败** |
| Linux，编辑器开启，完整构建和 CTest | **353/353，0 失败** |
| CTest 的真实 HD 原生加载、高清缓存、路由与新模型材质用例 | 两种配置都通过；每条已注册测试的名称、结果和时长见[逐项 TSV](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/MuMain/tests/network/ClientCTests.tsv)。 |
| 原 Chronicle 跨语言契约 | .NET 10 运行 110 个断言生成生产格式；原生 C++ production-wire 1/1，回传的 C++ request 被 .NET 接受。 |
| 原 Solo 跨语言契约 | .NET 10 原测试 1/1，284 技能、677 个物品定义、2,727 行；真实输出 89,842 字节，C++ budget_boundaries 与 budget_dotnet_bytes 2/2。没有使用手写替代样本。 |
| 可读性与空白 | 15 个门禁自测通过；严格检查为 0 violations；从基线到本次全部提交的 git diff --check 退出 0。没有修改门禁脚本或基线。 |

本机测试命令（使用各自独立生成目录）：

    cmake --build <build>
    ctest --test-dir <build> --output-on-failure
    python3 -m unittest discover -s tools/code-health/tests -v
    python3 tools/code-health/check_readability.py --strict --limit 10000
    git diff cb65f76a..HEAD --check

交叉语言的 .NET 全依赖初次带分析器编译时受云机内存限制；改为单进程、关闭编译期分析器后成功构建测试，再以原测试程序独立执行。原生运行、真实字节及其断言均未跳过。没有在线服务器、实体显卡或所有地图的游戏帧率统计。
