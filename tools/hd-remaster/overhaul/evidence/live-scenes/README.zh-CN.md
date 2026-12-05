# MuMain 真实客户端场景实帧

本次运行同一个真实 MuMain Linux Mesa OpenGL 客户端；定义好的同机位、固定种子、固定时间、定格角色与魔法通过客户端管线渲染。没有启动联网场景或实时玩家战斗；Boss 和 NPC 由本地脚本摆放。
输出为原生实际窗口读回，1920×1080 和 2560×1440。以下为代表图，完整无损 PNG 分辨率组另存于私有资料。

| 场景 | 1080p 代表 | 1440p 不同像素数 |
|---|---|---:|
| 登录 | [原版](login-1920x1080-stock.png) / [HD](login-1920x1080-overlay.png) | 46,708 |
| 创角 | [原版](character-1920x1080-stock.png) / [HD](character-1920x1080-overlay.png) | 220,545 |
| 勇者大陆／铁匠和角色 | [原版](town-1920x1080-stock.png) / [HD](town-1920x1080-overlay.png) | 820,732 |
| 仙踪林 | [原版](noria-1920x1080-stock.png) / [HD](noria-1920x1080-overlay.png) | 2,886,618 |
| 冰风谷 | [原版](devias-1920x1080-stock.png) / [HD](devias-1920x1080-overlay.png) | 383,319 |
| 独立魔法阵演示 | [原版](lorencia-skill-1920x1080-stock.png) / [HD](lorencia-skill-1920x1080-overlay.png) | 836,069 |
| 地下城／Gorgon | 见私有原始图库 | 1,566,173 |
| 失落之塔／Balrog | 见私有原始图库 | 2,838,433 |
| 亚特兰蒂斯／Hydra | 见私有原始图库 | 2,405,074 |
| 死亡沙漠／Zaikan | 见私有原始图库 | 2,252,378 |
| 冰风谷／冰后与原生魔法 | [原版](devias-icequeen-1920x1080-stock.png) / [HD](devias-icequeen-1920x1080-overlay.png) | 396,341 |
| 勇者大陆／原生背包 | [原版](lorencia-inventory-1920x1080-stock.png) / [HD](lorencia-inventory-1920x1080-overlay.png) | 721,258 |

独立原版重复确认：24/24 组像素与 PNG SHA-256 一致。渲染器：llvmpipe (LLVM 19.1.7, 256 bits)。

勇者大陆 HUD 200% 最近邻局部： [原版](lorencia-hud-200pct-stock.png) / [HD](lorencia-hud-200pct-after.png)。此放大局部不是额外原生帧。

每张图的 SHA-256、A/B 像素数、独立原版复测和同画面魔法阵开关对照见 [scene-frames.json](scene-frames.json)。

创角画面中，本包使用通过保真门槛的 Logo/DK_body 躯干材质。DK_face 保留原版；创角差异范围在原生截图中实测定位到躯干，而不是脸部。

原生背包槽位与本地同样物品的 200% 最近邻局部：[原版](lorencia-inventory-200pct-stock.png) / [HD](lorencia-inventory-200pct-after.png)。

两个 1440p 无损代表组：[登录原版](login-2560x1440-stock.png) / [登录 HD](login-2560x1440-overlay.png)；[创角原版](character-2560x1440-stock.png) / [创角 HD](character-2560x1440-overlay.png)。
