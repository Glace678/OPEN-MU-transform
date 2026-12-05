# 游戏文字：原生分辨率轮廓字与 MU Grid 16 降级

## 字形来自哪里

游戏文字不再把 8×16 / 16×16 黑白点阵放大到非整数倍率。西文优先使用 Liberation Sans 2.1.5，中日韩优先使用 Noto Sans CJK 2.004；两套都带真正的 Regular 和 Bold。中文按简/繁、日文、韩文选择各自的汉字字形。两种字体都用 SIL OFL 授权。代码、普通构建和游戏启动**不向网络取字、不扫描系统字体**。

[打包清单、原文件名和 SHA-256](../resources/gamefonts/assets/mu-ui/outlines.txt) 对应四个未修改的上游文件，共 40,360,932 字节，分为 79 个资源块。CMake 配置时验证每块 SHA-256 和每个字包总长，避免损坏的字库进入解析器。Windows 从 EXE 的 RCDATA、Android 从 APK 的 assets、其他桌面端从只读程序段读取。普通维护者不用运行制包脚本；更新字库时，在拥有上述原版文件和许可证的情况下运行 [package_outlines.py](../tools/fonts/package_outlines.py)。[上游、作者与许可证](../resources/gamefonts/assets/mu-ui/OUTLINE-NOTICE.txt)。

`../src/source/Core/Text/OutlineText.cpp` 用随库 stb_truetype 把字形直接光栅化到目标像素高度。测量、折行与绘制共享小数进位的 advance、对偶字距和基线。度量/覆盖位图只在需要时生成，缓存按字体、字形与像素高度区分。一个中文字或一段拉丁文缺字时回退到 GNU Unifont 衍生的 MU Grid 16；整个矢量字包都没有时，整行回到原来的测量与绘制。两级都没有的 Unicode 字符保留可见替代符。这里使用的是**单通道灰度抗锯齿，不是依赖显示器排列的 RGB 子像素着色**。支持 UTF-16 代理对、常见组合标记与不拆分这些文本簇的折行，不承诺完整复杂文字塑形或彩色 emoji。

## 字号与宽屏

字号取决于 640×480 参考画布的较小缩放轴；加宽窗口不会把字或等比面板再拉宽。小/标准/大档均独立给辅助说明、正文、小标题、横幅设置像素高度。标准档的**行框**如下，实际笔画略矮于行框；辅助不大于正文，横幅不是正文的两倍。

| 分辨率 | 辅助 | 正文 | 小标题 | 横幅 |
| --- | ---: | ---: | ---: | ---: |
| 1280×720 | 11 | 13 | 14 | 19 |
| 1920×1080 | 17 | 19 | 21 | 28 |
| 2560×1440、3440×1440 | 23 | 26 | 29 | 38 |
| 3840×2160 | 34 | 38 | 43 | 56 |

按钮与有边界的单行标签先用角色字号测量；不够宽才以较小真实像素高度重新光栅化，不挤压已有纹理。长对话、聊天、任务和物品说明按真实字宽折行。切档保留 CWin/NewUI 缓存持有的四个字体描述符，通过排版修订号失效旧行。Windows 原生候选框/键盘、第三方编辑器、美术贴图里的 Logo/装饰字符串、伤害数字精灵条并非此文字渲染器的输出。游戏内文本、场景美术、点击热区的验证有不同边界；见[实拍、基线与复现步骤](typography-framebuffer.zh-CN.md)。

## 两种验证不要混用

- `core_ui_font_tests` 经原生字形/实际 DIB 检查灰阶、地域字形、粗细、半透明、按钮内边距，以及五种分辨率/三档字号下的测量与长中文折行。`core_ui_outline_fallback_tests` 把资源提供器替换为空，直接对照原来点阵的度量与输出字节。
- [原生离屏场景验收](typography-framebuffer.zh-CN.md)走实际游戏场景、贴图、OpenGL 后缓冲读取。不是字体样张，也不等于线上客户端/真机驱动测试。
- 下面的 [MU Grid 16 老样张](images/mu-grid-16-preview.png) 与历史覆盖数据**仅说明备用图集**，不是升级后游戏画质。

## 旧点阵备用字包的覆盖验证

在仓库根目录执行：

```sh
python3 MuMain/tools/fonts/check_coverage.py
```

可加 `--language zh-TW` 等单独核查。CMake 测试目标 `core_ui_font_tests` 检查区域字形、UTF-16/32、可见替代符、尺寸、游戏实际 DIB 写入、普通/粗体及数字图集边界。运行常规客户端测试时会一并执行。样张由 [preview.cpp](../tools/fonts/preview.cpp) 直接调用生产渲染器生成，不是后期拼出来的字体比较图。

点阵字包最初发布时在 Linux 实际运行以上 5 项测试（157 个断言通过）；编译/链接 Windows x64 PE 字体测试程序并核对资源表中所有 12 段与源文件一致；在 Android NDK r27c 下编译实际代码为 ARM64；用 API 36、AAPT2、应用清单及真实 res/assets 制作资源验证 APK，核对 12 段及原生控件 TTF 的字节。**资源验证 APK 不是完整游戏安装包**。没有在实体 Windows/Android 设备上带完整游戏 Data 验证所有屏幕；样张不代表已做实机截图。

## 复现备用点阵字库（普通构建不需要）

从上述固定版本下载 `unifont`、`unifont_upper`、`unifont_jp`、`unifont_t` 的 `-17.0.04.hex.gz`、`unifont-combining-17.0.04.txt` 和官方的 `OFL-1.1.txt`。安装 Python 和 fontTools 后：

```sh
python3 MuMain/tools/fonts/build_pixel_font.py --inputs <存有上述文件的目录>
python3 MuMain/tools/fonts/check_coverage.py
```

脚本在解析之前逐项验证源文件 SHA-256；成品 12 段依次拼接的 SHA-256 为 `abb2fbca5e9ed7fac7c7c1f09ddacb5da704ceef6a45f9382f4ab194171c7c6e`。正常编译和玩家游玩只用已提交的成品，不会下载字体。
