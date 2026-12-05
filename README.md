# OPEN-MU-transform

C++20 等轴角客户端与 .NET 10 服务端，可单独构建、测试和迭代。
两份首页均用中文维护：[另一份入口](README.zh-CN.md)。

| 入口 | 用途 |
| --- | --- |
| [MuMain](MuMain) | 游戏客户端、SDL3 输入、渲染、客户端 NativeAOT 网络库 |
| [OpenMU](OpenMU) | 游戏服务端、数据持久化和管理面板 |
| [OpenMU-数值重设计](OpenMU-数值重设计) | BalanceLab 模拟、数值方案和独立探针 |
| [tools/hd-remaster](tools/hd-remaster/README.md) | 高清素材的离线处理、对照与格式验证 |
| [Android](OpenMU-Android/README-zh-CN.md)、[HarmonyOS](OpenMU-HarmonyOS/BUILD-鸿蒙构建说明.md)、[iOS](OpenMU-iOS/BUILD-iOS构建说明.md) | 各端构建与移植入口；iOS 是预览脚手架，不等于生产就绪 |

## 从源码开始

从干净检出可编译和运行自包含测试，但不含商业游戏 Data；安装与依赖见[贡献指南](CONTRIBUTING.md)。

**Debian Linux**（仓库根目录，先装工具依赖）：

```sh
cmake -DASSETS_DIR="$PWD/MuMain/src/bin" -DTEMPLATE_DIR="$PWD/MuMain/src/config" -P MuMain/cmake/PrepareAssets.cmake
cmake -S MuMain -B MuMain/build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DENABLE_EDITOR=OFF -DBUILD_TESTING=ON
cmake --build MuMain/build-linux --target GenWireSizes
cmake --build MuMain/build-linux --parallel 4
ctest --test-dir MuMain/build-linux --output-on-failure
dotnet build OpenMU/src/MUnique.OpenMU.sln -c Release -p:ci=true
dotnet test OpenMU/tests/MUnique.OpenMU.Tests/MUnique.OpenMU.Tests.csproj -c Release
```

**Windows x64**（PowerShell，先装 Visual Studio 的 C++ 工具链和 .NET SDK 10）：

```powershell
cmake "-DASSETS_DIR=$PWD/MuMain/src/bin" "-DTEMPLATE_DIR=$PWD/MuMain/src/config" -P MuMain/cmake/PrepareAssets.cmake
cmake -S MuMain -B MuMain/build-windows -A x64 -DENABLE_EDITOR=OFF -DBUILD_TESTING=ON
cmake --build MuMain/build-windows --config Release --target GenWireSizes
cmake --build MuMain/build-windows --config Release --parallel 4
ctest --test-dir MuMain/build-windows -C Release --output-on-failure
dotnet build OpenMU/src/MUnique.OpenMU.sln -c Release -p:ci=true
dotnet test OpenMU/tests/MUnique.OpenMU.Tests/MUnique.OpenMU.Tests.csproj -c Release
```

编辑器 ON、协议双向夹具、Mesa 真实加载器、数值及 Python 检查见[贡献指南](CONTRIBUTING.md)。检查绿灯不代表真实商业素材、全部平台或在线负载均已验收。

## 找模块与玩法

- [架构总览](ARCHITECTURE.md)：四条跨层数据流及不允许手改的区域。
- [任务定位与代码规范](AGENTS.md)：UI、战斗、模型、协议等的最短入口。
- [世界编年史](OpenMU/docs/LivingNarrativeWorld.zh-CN.md)：可选玩法、远端模型配置和存档边界。
- [本地高清重制指南](tools/hd-remaster/README.zh-CN.md)：开关、缓存、原始素材保护与样机证据。
- [开发脚本](tools/dev/README.md)、[运维脚本](tools/ops/README.md)、[历史报告](docs/history)：不要把早期里程碑当作当前测试结论。

客户端基于 [sven-n/MuMain](https://github.com/sven-n/MuMain)，服务端基于 [MUnique/OpenMU](https://github.com/MUnique/OpenMU)。见[许可证](LICENSE)与[上游说明](docs/UPSTREAM.md)。
