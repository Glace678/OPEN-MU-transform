# 贡献指南

先用 [任务定位表](AGENTS.md) 找到最窄的改动范围，再读对应模块的导览卡。较大的重构分批提交，不把格式化、接口行为和测试改动混为一批。

## Debian Linux x64

从仓库根执行。要求 CMake 3.25+、Ninja、支持 C++20 的编译器、Clang 链接工具和 .NET SDK 10；依赖版本与 CI 安装步骤见 [Linux 工作流](.github/workflows/mumain-linux-build.yml)。只构建或跑合成夹具不需要商业客户端的 `Data`。

```sh
cmake -DASSETS_DIR="$PWD/MuMain/src/bin" -DTEMPLATE_DIR="$PWD/MuMain/src/config" \
  -P MuMain/cmake/PrepareAssets.cmake
for editor in OFF ON; do
  build="MuMain/build-linux-${editor}"
  cmake -S MuMain -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DENABLE_EDITOR="$editor" -DBUILD_TESTING=ON -DMU_BUILD_HD_ASSET_PROBE=ON
  cmake --build "$build" --target GenWireSizes
  cmake --build "$build" --parallel 4
  ctest --test-dir "$build" --output-on-failure
done
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 \
  python3 MuMain/tools/HdAssetProbe/contract_test.py MuMain/build-linux-OFF/bin/mu_hd_asset_probe
```

## Windows x64

在装有 .NET SDK 10、Visual Studio C++ 桌面工具链及 Windows SDK 的 PowerShell 执行。此入口使用 CMake 的 Visual Studio 生成器，不调用仓库的旧 x86 批处理。原生构建与 MinGW/Wine 分别见 [叙事工作流](.github/workflows/narrative-world.yml) 和 [Windows 工作流](.github/workflows/mumain-windows-build.yml)。

```powershell
cmake "-DASSETS_DIR=$PWD/MuMain/src/bin" "-DTEMPLATE_DIR=$PWD/MuMain/src/config" -P MuMain/cmake/PrepareAssets.cmake
foreach ($editor in "OFF", "ON") {
    $build = "MuMain/build-windows-$editor"
    cmake -S MuMain -B $build -A x64 "-DENABLE_EDITOR=$editor" -DBUILD_TESTING=ON
    cmake --build $build --config Release --target GenWireSizes
    cmake --build $build --config Release --parallel 4
    ctest --test-dir $build -C Release --output-on-failure
}
```

## 服务端、数值和协议

以下命令从根目录运行。服务端单元测试不要求数据库；显式运行 PostgreSQL 集成测试前按 [PostgreSQL 工作流](.github/workflows/frame-pipeline-postgres.yml) 设置隔离实例及测试环境变量。不要对生产库跑集成测试。

```sh
dotnet build OpenMU/src/MUnique.OpenMU.sln -c Release -p:ci=true
dotnet test OpenMU/tests/MUnique.OpenMU.Tests/MUnique.OpenMU.Tests.csproj -c Release
dotnet build OpenMU-数值重设计/src/BalanceLab/BalanceLab.csproj -c Release
python3 OpenMU/tests/NarrativeContract/check_opcode.py
```

下面复现 C# → C++ → C# 世界编年史协议夹具（Linux；Windows 将 `/tmp` 换成独立可写目录，加入 `--config Release` / `-C Release`）。

```sh
scratch="$(mktemp -d)"
dotnet run -c Release --project OpenMU/tests/NarrativeContract -- "$scratch/chronicle.bin"
cmake -S MuMain/tests/chronicle_contract -B "$scratch/wire" -DNARRATIVE_FIXTURE="$scratch/chronicle.bin"
cmake --build "$scratch/wire" --config Release
ctest --test-dir "$scratch/wire" -C Release --output-on-failure
dotnet run -c Release --no-build --project OpenMU/tests/NarrativeContract -- \
  --native-request "$scratch/wire/native-request.bin"
```

数值验证请走 [BalanceLab 指南](OpenMU-数值重设计/README.md) 与 [SoloTides 合约工作流](.github/workflows/solo-tides-contract.yml)，只编译 BalanceLab 不能证明运行时数值不变。

## Python 与提交前检查

- 高清工具用独立 venv 安装 [requirements.txt](tools/hd-remaster/requirements.txt)；依赖 Blender 的验证用可用版本，不强装到生产机器。
- `python3 -m unittest discover -s tools/hd-remaster/tests -p 'test_*.py'`
- `python3 -m unittest discover -s tools/code-health/tests -p 'test_*.py'`
- `python3 tools/code-health/check_readability.py --strict`
- `git diff --check`

构建产物、下载的商业素材、凭据、签名密钥不得提交。PR 列出实际运行的命令、平台和通过数，未执行项注明原因；发布操作与向 main 合并由维护者决定。
