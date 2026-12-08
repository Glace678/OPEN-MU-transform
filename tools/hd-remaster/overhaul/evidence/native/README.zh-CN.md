# MuMain 原生高清验收

- 安装后的 Rebuilt-v2：40 组 OpenGL 工作台对照，80 对 1920×1080 / 2560×1440 无损原始帧，合计 160 张全尺寸 PNG。
- 两路共用动作关键帧、机位、光照与数据目录，只有客户端 HD 标志不同；工作台无地图、战斗事件或联网会话。
- 渲染设备：llvmpipe (LLVM 19.1.7, 256 bits)。Linux Mesa 软件 OpenGL，不是实体 GPU 或 Windows 图形设备。
- 原始工作台对比大图（PNG）与逐帧清单已移出 Git 版本控制，可通过上一级 `overhaul_native_frames.py` 在本地输出目录生成；下方保留公开代表组与合成契约的实测覆盖记录（均未缩放、重绘或借用 Blender 图片）。
- 实帧按烘焙 SHA 验证覆盖 20 张唯一生图纹理，与安装包的总量分开统计。

## 公开代表组

- item-wing01: 1920×1080 原版 / HD 已核验 · 2560×1440 原版 / HD 已核验
- item-archangelus: 1920×1080 原版 / HD 已核验 · 2560×1440 原版 / HD 已核验
- monster-monster211: 1920×1080 原版 / HD 已核验 · 2560×1440 原版 / HD 已核验
- monster-monster44: 1920×1080 原版 / HD 已核验 · 2560×1440 原版 / HD 已核验
- npc-storage01: 1920×1080 原版 / HD 已核验 · 2560×1440 原版 / HD 已核验
- npc-manboots02: 1920×1080 原版 / HD 已核验 · 2560×1440 原版 / HD 已核验
- player-art-detail-armormale62: 1920×1080 原版 / HD 已核验 · 2560×1440 原版 / HD 已核验
- player-art-detail-armormale40: 1920×1080 原版 / HD 已核验 · 2560×1440 原版 / HD 已核验

## 独立合成 UI / 地表 / 加法合约

下列人工构造素材经真实客户端 Bitmaps、RenderBitmap、GPU 上传和读回验证。不是游戏 HUD、地图或技能截图。
- ui: 原版 / HD 已核验
- tile: 原版 / HD 已核验
- additive: 原版 / HD 已核验

每组的模型、纹理、投影、图像 SHA-256、显存尺寸与形状误差在本地复跑时输出至 `native-frames.json`。城镇、登录、实战和正式 HUD 实景没有在此验收。
