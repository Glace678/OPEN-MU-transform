# 游戏里的字：MU Grid 16

![实际渲染器绘制的字体样张。不是游戏截图。](images/mu-grid-16-preview.png)

## 改了什么

登录、选角、菜单、聊天和输入框、角色/怪物名、物品、技能提示、商店、HUD、可绘制的地图文字和制作人员名单，共用随包的 **MU Grid 16**。伤害和 HUD 的数字贴图只替换 0–9；同张图的其余图案保留。标题、正文、按钮仍有字号与粗细之分。像素按 8×16 或 16×16 格绘制，大字整倍放大，小字按像素覆盖率缩小。文字测量与绘制共用字宽，换行、聊天光标和横向滚动不再依据系统字体的宽度估算。换语言后，已经缓存的地上物品名称也会刷新。

### 为什么不是直接搬一套“原版”字

[MUnique/OpenMU](https://github.com/MUnique/OpenMU) 是服务端；它介绍的客户端是 [sven-n/MuMain](https://github.com/sven-n/MuMain)。[上游这版的字体目录](https://github.com/sven-n/MuMain/tree/aaa2c068cec03e67ee5cdbfac4df5b86cb56781d/src/bin/fonts) 包含 Liberation Sans、DejaVu Sans、Noto（简中/日文/繁中）、NanumGothic、Cousine 以及地图名字体 MuMapName-Italic，不是一套全语种点阵字。本仓库此前又会根据系统、语种或配置挑字，因此相同的控件也能看起来不一样。这次重做的是同一种复古像素风格，**不是对某套原始游戏字逐字复刻**。

源字形为 [GNU Unifont 17.0.04](https://unifoundry.com/pub/unifont/unifont-17.0.04/font-builds/)，使用其 [SIL Open Font License 1.1](https://unifoundry.com/OFL-1.1.txt) 选项。派生字体已改名；[作者署名](../resources/gamefonts/assets/mu-ui/NOTICE.txt)和[许可证](../resources/gamefonts/assets/mu-ui/OFL.txt)随包，不依赖 Windows 或安卓自带的宋体、雅黑等。旧自定义系统字体配置不再改变游戏字形，玩家仍能调字号。

## 语言、输入与包体

* 检查 60 份本地化资源，合并各语言实际使用的英文回退。以下均覆盖每份资源出现的所有可见码位，全部去重 2,807 个。此处是**字形覆盖**，不是新增翻译；比如法、韩、越当前仍有英文回退。
* 英语 92，德语 107，西班牙语 105，法语 93，印尼语 93，日语 1,295，韩语 124，波兰语 107，葡萄牙语 112，俄语 158，菲律宾语 91，乌克兰语 160，越南语 108，简中 1,560，繁中 1,608。
* 并非只保留游戏中已有的字。通用字符表有 115,321 项，另有 10,003 项日本字形和 26,833 项台湾字形差分。玩家名、聊天和服务器文字同样查随包字库；无字显示统一的替代符，不会静默换到操作系统字体。支持 UTF-16 代理对和常见组合重音，不承诺完整 Unicode、彩色 emoji、任意文字塑形或全部未来输入。
* 核心字库 5,851,086 字节（约 5.58 MiB）。Windows 将 12 段作为 RCDATA 写进 EXE；从任意工作目录启动都能找到。Android 用 AAssetManager 从 APK 的 `assets/mu-ui/` 直接取同样的字节，不查外置 Data、系统字体或网络。Android 启动/设置等普通控件另带约 3.35 MiB 的同源 TTF 子集；其字形范围小于游戏内字库。其余桌面目标使用静态数据段。
* 原就绘在 Logo、地图入场装饰、HIT/MISS 等美术图片里的文字、第三方开发工具窗口，以及系统软键盘和 IME 候选框没有重绘。游戏内聊天输入内容归游戏渲染器控制；外部键盘界面仍由设备控制。

## 如何验证

在仓库根目录执行：

```sh
python3 MuMain/tools/fonts/check_coverage.py
```

可加 `--language zh-TW` 等单独核查。CMake 测试目标 `core_ui_font_tests` 检查区域字形、UTF-16/32、可见替代符、尺寸、游戏实际 DIB 写入、普通/粗体及数字图集边界。运行常规客户端测试时会一并执行。样张由 [preview.cpp](../tools/fonts/preview.cpp) 直接调用生产渲染器生成，不是后期拼出来的字体比较图。

本次在 Linux 实际运行以上 5 项测试（157 个断言通过）；编译/链接 Windows x64 PE 字体测试程序并核对资源表中所有 12 段与源文件一致；在 Android NDK r27c 下编译实际代码为 ARM64；用 API 36、AAPT2、应用清单及真实 res/assets 制作资源验证 APK，核对 12 段及原生控件 TTF 的字节。**资源验证 APK 不是完整游戏安装包**。没有在实体 Windows/Android 设备上带完整游戏 Data 验证所有屏幕；样张不代表已做实机截图。

## 复现字库（普通构建不需要）

从上述固定版本下载 `unifont`、`unifont_upper`、`unifont_jp`、`unifont_t` 的 `-17.0.04.hex.gz`、`unifont-combining-17.0.04.txt` 和官方的 `OFL-1.1.txt`。安装 Python 和 fontTools 后：

```sh
python3 MuMain/tools/fonts/build_pixel_font.py --inputs <存有上述文件的目录>
python3 MuMain/tools/fonts/check_coverage.py
```

脚本在解析之前逐项验证源文件 SHA-256；成品 12 段依次拼接的 SHA-256 为 `abb2fbca5e9ed7fac7c7c1f09ddacb5da704ceef6a45f9382f4ab194171c7c6e`。正常编译和玩家游玩只用已提交的成品，不会下载字体。
