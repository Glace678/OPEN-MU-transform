# 命名贴图的 CPU 像素保留契约

按成员使用查过整个客户端及原生测试工具，也沿着接收动态索引的函数查了调用者。RGBA 仅在 **RHI 上传返回有效句柄之后**释放。逻辑尺寸、GPU 尺寸、纹理号、引用数、RGB/Alpha 混合标记都不依赖 CPU 像素生命周期。

| 实际读取 / 写入方 | 保留决策 |
|---|---|
| UIControls.cpp：字体图集扩容、栅格拷贝与局部/整区上传 | BITMAP_FONT 保留，逻辑行距不变。 |
| GlobalBitmap.cpp：ApplyDigitStrip 将数字写入原尺寸图集 | BITMAP_FONT + 1 保留。 |
| ZzzInventory.cpp：CreateGuildMark 和 RenderGuildColor 重写纹章 | BITMAP_GUILD 保留。 |
| ZzzInventory.cpp：CreateCastleMark(Type) 在 CastleSiegePackets.cpp 传入地图标记索引 | BITMAP_INTERFACE_MAP 保留。 |
| 原生 HdAssetProbe 用引擎索引范围外的自定义 ID 检查完整 RGBA 和驻留统计 | 引擎编号范围外的 ID 保守保留；不按可执行文件名区别处理。 |
| ZzzBMD.cpp 中也有 Buffer，实际是 LIGHTMAP_t 的独立 RGB 缓冲 | 不是 BITMAP_t，不触碰。 |
| 地形高度 / 光照单独读取原图；皮肤、头发、模型和静态 UI 的着色读取 GPU 纹理或标记 | 不保留第二份 BITMAP_t RGBA。 |

相同索引重复加载沿用原引用/覆盖逻辑，失败时不会提交后面的请求。HD 纹理上传失败可重试原尺寸。JPEG 在 GL 上仍是 RGBA8，而供材质选择混合方式的 Components 仍为 3。

## 复现实测

1. 用相同工具链、Release、Ninja、CMAKE_EXPORT_COMPILE_COMMANDS=ON 分别配置当前版本和干净的 cb65f76a。两边均运行正常的资产准备、GenWireSizes 和本机 Linux 构建。
2. 以当前仓库中的 build_scalar_texture_reference.py 传入旧构建目录和新输出目录，链接同一个驱动，只替换被测位图实现；旧构建目录内需有 BMDInstanceContract。没有系统 Ninja 时用 --ninja 指向所用 Ninja。
3. 运行下方命令。脚本位于本目录；完整压测需 Pillow，常规 CTest 用例只需 Python 标准库。

    python3 TextureBatchContract.py <新构建目录>/tests/render/texture_batch_probe --benchmark --reference <新输出目录>/baseline-probe

4. 基准不计合成素材和事后校验耗时：固定种子产生 48 张 1024×1024 OZJ、16 张相同尺寸的 OZT，另加两张可变小图。计时包括文件读取、解码、原顺序登记与上传，直到真实 GL 的 glFinish 返回。五轮交替顺序、报告中位数；在计时外读回**每一张**纹理，比较像素校验和和所有 GL 纹理编号的顺序。离屏环境使用 Mesa 软件渲染，已经是目标尺寸的合成图关闭二次高清转换；高清包的原尺寸/替代尺寸走另一份原生 HDCache 契约。

## 本次测量（基线 cb65f76a）

禁用显示器，用同一台 Linux 云机、同一 Mesa 驱动、相同字节的输入文件和相同校验驱动。每轮单独创建 OpenGL 3.3 上下文；交替测试顺序，减少机器负载变化对单一实现的偏置。表中为每次从磁盘文件读取到 GPU 完成上传的毫秒数，不含生成测试素材或事后的校验。此表测的是合成纹理路径，不是整个主城切图耗时。

| 轮次 | 旧版串行 (ms) | 新版串行 (ms) | 新版 4 工作线程 (ms) |
|--:|--:|--:|--:|
| 1 | 1462.990 | 1332.320 | 723.528 |
| 2 | 1852.420 | 1487.220 | 819.931 |
| 3 | 1724.760 | 1854.730 | 833.000 |
| 4 | 1823.250 | 1625.760 | 815.395 |
| 5 | 1943.180 | 1421.880 | 1120.730 |
| 中位数 | **1823.250** | **1487.220** | **819.931** |

- 旧版串行相对新版并行：**2.224 倍**；同为新版代码，只比较串行与并行：**1.814 倍**。
- 64 张静态纹理的 CPU RGBA 常驻量：268,435,456 → 0 字节。两张可变字体/纹章纹理：8,192 → 8,192 字节，均可读写。这里不计驱动显存、瞬时解码缓冲，也不是整个游戏的进程驻留内存。
- 对每张纹理读回 GPU 像素：所有 15 次运行的 RGBA 校验结果均为 13840906138356797391，纹理号登记顺序的 SHA-256 均为 5f7e0562019981c8360a4318ae9c1b10190be6cb1977bae7120405578643b36a。
- 失败顺序、相同索引重复加载的引用计数、逻辑和物理尺寸、RGB/Alpha 混合标记、清空后占用归零，也均由同一个真实客户端探针断言。
