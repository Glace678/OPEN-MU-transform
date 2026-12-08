# 角色蒙皮：原生对照、边界与复现

对照基线为 `main@2afded8254b69f22a814c10bfa677ca52afa5a84`，不是假设的逐顶点旧引擎。该版本本来就有 GPU 蒙皮、三段 UBO 环和动画线程池。本改动保留已有 RHI 对齐和围栏机制，重点是索引复用、顺序安全的部件合并、不同骨骼索引与外层姿态原样恢复，以及去掉每次挂点求解的临时堆数组。

## 百人基准

Linux x86-64 Release，Clang 19；真实 SDL 离屏 OpenGL，Mesa 25.0.7 llvmpipe，`LP_NUM_THREADS=3`。160 个可见合成角色（3 种外形、16×10 阵列）、每人 32 骨、8 个有不同材质分组的活动部件。每帧 **1,280 个部件、1,167,360 个实际提交的三角形**，另对每个角色调用一次生产挂点查询。顶点/法线骨索引、Dummy、透孔纹理都在输入中；没有商用游戏资产。基准使用真实 `Animation`、`AnimationTransformOnlySelf`、`Transform`、`RenderBody` 和驱动提交，不用模拟渲染器或估算的 draw 数。

三轮轮换 main、PR GPU、PR 标量参考；每轮每种模式启动独立进程，8 帧预热后采 40 帧，共 360 帧。下表 ms 为该模式 120 帧的中位数（括号 p95）。

| 渲染版本 | 完整帧 ms | CPU 提交阶段 ms | CPU 姿态/蒙皮 ms | Draws/帧 | C++ 堆分配/帧 |
|---|---:|---:|---:|---:|---:|
| main 实际默认 GPU | 151.467 (315.310) | 149.620 (313.739) | 0.727 (2.931) | 1280 | 160 |
| PR 默认，常驻索引 GPU | **104.253 (164.638)** | **103.053 (163.083)** | **0.625 (1.923)** | **320** | **0** |
| PR，强制精确 CPU 回算 | 130.387 (250.694) | 128.615 (246.846) | 7.528 (14.990) | 1280 | 0 |

软件设备上中位整帧下降 **31.2%**，draw 数下降 **75%**。完整帧含 `glFinish`，提交阶段不含尾部 `glFinish`，但包括软件驱动执行与背压；CPU 姿态/蒙皮列按墙钟单独计量动画、挂点、Transform，强制 CPU 版还含显式顶点和法线回算。C++ 堆分配是渲染进程的 `operator new/new[]`，不含驱动/系统内部分配、冷加载或第一次创建线程。不是实体显卡、手机或正式服帧率。合批未跨角色，也不重排透明物体；不同纹理、脚本、流动网格、布料以及混合选择都是边界，效果复杂的真实场景降幅会不同。[全部 360 个样本](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/MuMain/tests/render/skeletal-evidence/frames.csv) / [分位数](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/MuMain/tests/render/skeletal-evidence/timings.json)。

最终版本以外，保留了同负载的全部两轮独立开发阶段对照（每轮另有 360 个样本）：[首次提交](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/MuMain/tests/render/skeletal-evidence/frames-initial.csv)中完整帧中位数由 146.103 降至 95.819 ms（34.4%），[局部乘加修正后](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/MuMain/tests/render/skeletal-evidence/frames-fma-only.csv)从 147.882 降至 102.189 ms（30.9%）。三次实验每帧 draws 均为 1,280→320，C++ 分配均为 160→0。软件渲染器与同机调度使绝对时间有波动，不将最理想的一轮当作最终结果。

## 视觉和数值

`BMDFrameProbe` 两次独立启动：一次默认 GPU，一次 `OPENMU_BMD_CPU_SKINNING=1`，后者从生产 CPU 回算的坐标、法线和光照提交。在各材质着色器共享的情况下，此 A/B 直接验收索引、位置、光照、UV、颜色、挂点、隐藏和绘制顺序，不声称独立验证共享的每一行片元代码。15 组**非空**原生 RGBA8 帧逐字节相同（983,040 像素）。另有 4 个不触发已修复错误的经典对照，直接用同份探针分别链接真实 main/PR：普通不透明+镂空、半透明、加法发光、隐藏部件，262,144 像素也完全相同。[每张原始 RGBA 的 SHA-256 和非背景像素数](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/MuMain/tests/render/skeletal-evidence/pixel-hashes.json)。错误的旧法线、旧流光绑定等本就应该发生变化，不把这些修复伪装成与历史错误图一致。

托管 Release 最初在普通帧捕获到 1 个色阶、1 个像素差异。用 GCC 14 和 Clang 19 的 x86-64-v3（FMA）目标复现；保持旧绑定和测试场景不变，仅让旧矩阵/法线运算禁用浮点乘加融合便恢复原 GPU 哈希。现只在局部 BMD 标量回算固定乘加顺序，不动全项目优化；GCC 默认目标、GCC x86-64-v3、Clang x86-64-v3 各自 15 组严格逐字节通过，无测试容差。同时在 GCC 的 x87 运算模式运行了会区分融合/非融合结果的回归用例；不等于 32 位显卡像素实测。这里不主张依照不同驱动实现的 GLSL `dot` 在未测设备上也逐位相等。

![标量与硬件路径，纹理、透明、加法、流光与金属](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/MuMain/tests/render/skeletal-evidence/cpu-gpu-1.png?raw=true)
![标量与硬件路径，油膜、阴影和三个装备等级](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/MuMain/tests/render/skeletal-evidence/cpu-gpu-2.png?raw=true)
![标量与硬件路径，最高装备等级、平色、隐藏、缩放和多层流光](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/MuMain/tests/render/skeletal-evidence/cpu-gpu-3.png?raw=true)

独立 EGL 变换反馈实际编译生产着色器，在桌面 GL 3.3 与 GLES 3 两条语言路径核对混合骨节点、缩放和光照/UV，与独立标量公式比对最大误差 `1.93e-6`；接近投影奇点及非有限输入的阴影误差 `1.06e-6`。SSE2、AVX2 与强制标量经过别名矩阵、首尾帧、零键帧、旋转最短弧和锁根切换的验证。NEON 已接入但未在 ARM 真机运行。

160×200 骨的生产姿态对照，在各自 64 帧测量的 3 次运行中，串联解算的中位数为 1.792 ms，三名常驻工作线程加主线程为 0.554 ms（各次中位数的中位数）。首次载入后求解、预热后每帧均 0 次 C++ `new`；创建工作线程一次性 3 次。角色按包围球过滤预计算，必要时实际绘制会回到按需求解；沿用原有 `EnableAnimationTaskPool` 选项，不擅自改变默认值。

## 复现

按项目现有说明在 Linux 配好 MuMain CMake、SDL、Mesa 和 .NET。配置 `-DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release`，构建全部目标后：

```sh
ctest --test-dir build --output-on-failure
python3 MuMain/tests/render/bmd_frame_contract.py build/tests/render/BMDFrameProbe --keep /tmp/mu-matched
python3 MuMain/tests/render/bmd_shader_transform_feedback.py
```

对真实 main 重建同一基准，可在**临时 detached worktree** 的 `MuMain/tests/render` 中复制 PR 的 `BMDFrameProbe.cpp` 并仅于其 `CMakeLists.txt` 末尾追加以下两行；用相同编译器、依赖和 Release 选项构建 `BMDFrameProbe`，无需修改旧引擎实现。将 NativeAOT 库置于探针可加载的路径（本次为构建树的 `src`）。

```cmake
add_executable(BMDFrameProbe BMDFrameProbe.cpp "${CMAKE_SOURCE_DIR}/src/source/App/Platform/Windows/Winmain.cpp")
target_link_libraries(BMDFrameProbe PRIVATE MuClient::MuClient)
```

```sh
export LP_NUM_THREADS=3 SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1
python3 MuMain/tests/render/bmd_crowd_benchmark.py /path/to/main/BMDFrameProbe /path/to/pr/BMDFrameProbe /tmp/mu-bench
/path/to/main/BMDFrameProbe classic-control /tmp/mu-classic-main
/path/to/pr/BMDFrameProbe classic-control /tmp/mu-classic-pr
for i in 0 1 2 12; do cmp /tmp/mu-classic-main/pass$i.rgba /tmp/mu-classic-pr/pass$i.rgba || exit 1; done
```

真实游戏中不需选项即可使用索引 GPU 路径；布料、需要逐角变形的波浪/特定贴花，以及无静态缓冲时仍有 CPU 回退。设置 `OPENMU_BMD_CPU_SKINNING=1` 并重启可用于诊断。仅在白名单目录内改动；不需要外部模型、网络服务或更换地形/UI 系统。
