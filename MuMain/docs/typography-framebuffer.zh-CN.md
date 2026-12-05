# 字体升级的原生离屏验证

这里验证的是实际客户端画面，不是重新绘制的 UI 仿图。探针走客户端启动初始化，读取原版场景、模型、UI 纹理与本地化。在 SDL/OpenGL 渲染完成后直接读取后缓冲，未用浏览器或图像编辑工具重画文字。登录探针另外对三个账户入口按钮的中心与按钮间隙做真实窗口命中测试，不触发账户操作。

这次验收离线进行。服务器名、版本号、创角窗口的可见状态、罗兰西亚角色属性与通告是固定的测试输入，不代表访问了线上服务器或走完真实登录协议。运行时参考资源来自公开上游 [Mutizens/MuMain f2ccba9c](https://github.com/Mutizens/MuMain/tree/f2ccba9cae136418199cef3fbd04dcccc71fb74a/src/bin/Data)，原素材不随本 PR 重发。上游与本项目的音频和部分数据表目录有所不同；离屏取证不验证这些文件。原生操作系统窗口或显卡驱动行为亦不在此截图的验证范围内。

## 重跑

1. 准备兼容的原版客户端 `Data`。以 `2afded82` 作为修复前版本，仅移植验收入口（`TypographyFrameProof.cpp`、CMake 的探针源文件登记以及 `Winmain.cpp` 中 `MU_TYPOGRAPHY_FRAME_PROOF` 检查）。不要把字体或排版修复应用到基线。
2. 基线和修复版都使用 `-DBUILD_TESTING=ON -DENABLE_FRAMEBUFFER_CAPTURE_TESTS=ON` 配置并构建。准备 Python Pillow。
3. Linux / Mesa 无窗口环境例子：

```sh
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=2 \
  python3 MuMain/tests/ui/typography_framebuffer_probe.py \
  /path/to/baseline/Main /path/to/candidate/Main /path/to/Data /path/to/frames
```

脚本为每个场景断言成功退出、尺寸正确、后缓冲非空。每个 PNG 附 SHA-256，并保留客户端日志。单独重跑可加 `--scene login` 或 `--variant candidate`。默认逐帧启动，内存充足时可设 `--jobs 2`。

## 修复前后对照

| 场景 | 1920×1080 | 2560×1440 |
| --- | --- | --- |
| 登录 | [修复前](images/typography-framebuffer/baseline-login-1920x1080.webp) / [修复后](images/typography-framebuffer/candidate-login-1920x1080.webp) | [修复前](images/typography-framebuffer/baseline-login-2560x1440.webp) / [修复后](images/typography-framebuffer/candidate-login-2560x1440.webp) |
| 创角 | [修复前](images/typography-framebuffer/baseline-character-1920x1080.webp) / [修复后](images/typography-framebuffer/candidate-character-1920x1080.webp) | [修复前](images/typography-framebuffer/baseline-character-2560x1440.webp) / [修复后](images/typography-framebuffer/candidate-character-2560x1440.webp) |
| 罗兰西亚 HUD | [修复前](images/typography-framebuffer/baseline-town-1920x1080.webp) / [修复后](images/typography-framebuffer/candidate-town-1920x1080.webp) | [修复前](images/typography-framebuffer/baseline-town-2560x1440.webp) / [修复后](images/typography-framebuffer/candidate-town-2560x1440.webp) |

对照表中的画面保留原始分辨率，提供无损 WebP；已逐像素验证解码结果与原生 PNG 完全相同。无损 PNG 也可按上面命令重建。 [验收原始 PNG 的 SHA-256](images/typography-framebuffer/framebuffer-png.sha256)。

版权与版本号局部，原生像素无损裁图：[修复前](images/typography-framebuffer/baseline-login-footer-detail.png) / [修复后](images/typography-framebuffer/candidate-login-footer-detail.png)。
服务器名局部：[修复前](images/typography-framebuffer/baseline-login-server-detail.png) / [修复后](images/typography-framebuffer/candidate-login-server-detail.png)。
账户入口按钮局部：[修复前](images/typography-framebuffer/baseline-login-buttons-detail.png) / [修复后](images/typography-framebuffer/candidate-login-buttons-detail.png)。

## 登录框与版号实测

| 分辨率 | 登录框纹理约宽 × 高（修复前 → 修复后） | 版号高对比笔画像素离左边 / 底边 |
| --- | --- | --- |
| 1920×1080 | 985×550 → 741×552 px，宽高比 1.790 → 1.342 | 0 / 0 → 28 / 21 px |
| 2560×1440 | 1316×733 → 986×733 px，宽高比 1.795 → 1.344 | 0 / 3 → 37 / 28 px |

以上是按原版面板不透明纹理在实际帧中匹配的估计值，不是直接读取窗口宽高设定。匹配的取样 RGB 平均绝对误差为 0。修复后与原始 329×245 画稿的 1.343 宽高比一致，横向约缩减四分之一。人工检查两种分辨率，Valhalla 的 V 和 Webzen 的 W 清晰可辨，三个账号辅助按钮的字未压边。

要复核数字，安装 NumPy 和 SciPy，然后运行：

```sh
python3 MuMain/tests/ui/typography_framebuffer_measure.py /path/to/Data /path/to/frames
```

本次帧使用 Clang 19 Release、SDL offscreen 和 Mesa llvmpipe；候选客户端二进制的
SHA-256 是 `c9c8bdd30cff28ee0952317f908f0ae58486aecafdc0103f2cc0774fd9b0ccdd`。

其他界面的具体范围、原生库存拖放验证及未覆盖状态见[覆盖矩阵](ui-typography-coverage.zh-CN.md)。

额外回归：主城的离线入口不运行会联网的完整初始化，但显式调用与游戏相同的地图名提示层初始化。该图层也在构造时就默认隐藏。修订前的一次采样出现 166×90 黑块；诊断中在没有纹理时激活提示层，重现的整张 1080p 帧与异常样本 SHA-256 完全相同。探针现在断言固定罗兰西亚视角中的这块地面不会被纯黑覆盖。
