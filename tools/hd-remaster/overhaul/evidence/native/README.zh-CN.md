# MuMain 原生高清验收

- 安装后的 Rebuilt-v2：40 组 OpenGL 工作台对照，80 对 1920×1080 / 2560×1440 无损原始帧，合计 160 张全尺寸 PNG。
- 两路共用动作关键帧、机位、光照与数据目录，只有客户端 HD 标志不同；工作台无地图、战斗事件或联网会话。
- 渲染设备：llvmpipe (LLVM 19.1.7, 256 bits)。Linux Mesa 软件 OpenGL，不是实体 GPU 或 Windows 图形设备。
- 本目录为代表组，未缩放、重绘或借用 Blender 图片。完整图集私有，不含游戏原包。
- 实帧按烘焙 SHA 验证覆盖 20 张唯一生图纹理，与安装包的总量分开统计。

## 公开代表组

- item-wing01: 1920×1080 [原版](captures/item-wing01--1920x1080--stock.png) / [HD](captures/item-wing01--1920x1080--overlay.png) · 2560×1440 [原版](captures/item-wing01--2560x1440--stock.png) / [HD](captures/item-wing01--2560x1440--overlay.png)
- item-archangelus: 1920×1080 [原版](captures/item-archangelus--1920x1080--stock.png) / [HD](captures/item-archangelus--1920x1080--overlay.png) · 2560×1440 [原版](captures/item-archangelus--2560x1440--stock.png) / [HD](captures/item-archangelus--2560x1440--overlay.png)
- monster-monster211: 1920×1080 [原版](captures/monster-monster211--1920x1080--stock.png) / [HD](captures/monster-monster211--1920x1080--overlay.png) · 2560×1440 [原版](captures/monster-monster211--2560x1440--stock.png) / [HD](captures/monster-monster211--2560x1440--overlay.png)
- monster-monster44: 1920×1080 [原版](captures/monster-monster44--1920x1080--stock.png) / [HD](captures/monster-monster44--1920x1080--overlay.png) · 2560×1440 [原版](captures/monster-monster44--2560x1440--stock.png) / [HD](captures/monster-monster44--2560x1440--overlay.png)
- npc-storage01: 1920×1080 [原版](captures/npc-storage01--1920x1080--stock.png) / [HD](captures/npc-storage01--1920x1080--overlay.png) · 2560×1440 [原版](captures/npc-storage01--2560x1440--stock.png) / [HD](captures/npc-storage01--2560x1440--overlay.png)
- npc-manboots02: 1920×1080 [原版](captures/npc-manboots02--1920x1080--stock.png) / [HD](captures/npc-manboots02--1920x1080--overlay.png) · 2560×1440 [原版](captures/npc-manboots02--2560x1440--stock.png) / [HD](captures/npc-manboots02--2560x1440--overlay.png)
- player-art-detail-armormale62: 1920×1080 [原版](captures/player-art-detail-armormale62--1920x1080--stock.png) / [HD](captures/player-art-detail-armormale62--1920x1080--overlay.png) · 2560×1440 [原版](captures/player-art-detail-armormale62--2560x1440--stock.png) / [HD](captures/player-art-detail-armormale62--2560x1440--overlay.png)
- player-art-detail-armormale40: 1920×1080 [原版](captures/player-art-detail-armormale40--1920x1080--stock.png) / [HD](captures/player-art-detail-armormale40--1920x1080--overlay.png) · 2560×1440 [原版](captures/player-art-detail-armormale40--2560x1440--stock.png) / [HD](captures/player-art-detail-armormale40--2560x1440--overlay.png)

## 独立合成 UI / 地表 / 加法合约

下列人工构造素材经真实客户端 Bitmaps、RenderBitmap、GPU 上传和读回验证。不是游戏 HUD、地图或技能截图。
- ui: [原版](synthetic/ui-stock.png) / [HD](synthetic/ui-overlay.png)
- tile: [原版](synthetic/tile-stock.png) / [HD](synthetic/tile-overlay.png)
- additive: [原版](synthetic/additive-stock.png) / [HD](synthetic/additive-overlay.png)

每组的模型、纹理、投影、图像 SHA-256、显存尺寸与形状误差见 [native-frames.json](native-frames.json)。城镇、登录、实战和正式 HUD 实景没有在此验收。
