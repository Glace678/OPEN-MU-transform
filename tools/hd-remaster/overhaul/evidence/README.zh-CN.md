# 高清贴图验证证据

这是六域精选资产的可复核记录，不是全游戏逐张重绘。Git 只提交证据与原生画面对比，不存原版资源文件、生图参考原件或安装资源。

- `art-references.csv`：138 张真实内置生图 PNG 的 SHA-256，112 张实际入包、26 张未通过，均能追溯。
- `textures.csv`：121 张已交付纹理，含 112 张真生图与 9 张明确分列的确定性材质。22 张 GL_REPEAT 在回读后 C0/C1 均为 0；13 张 OZJ 加法黑区经 Pillow 和 MuMain libturbojpeg 实际解码，峰值均为 0。
- `models.csv`：1,324 个安全细化模型，含 385 个静态场景物件；小地图、动态特效及越界几何保留原版。含七个初始职业的五部件绑定证据。
- `blender-uv-bake.json`：按批次保存 Blender 4.3.2 Cycles 的独立实际 UV 烘焙验证。只对文件中实际测量的样本作证，不用 Blender 图冒充游戏帧。
- `source-match.json`、`coverage.json`、`uv-coverage.json`：原版 SHA 比对、可寻址原版的数量、实际入包清单与 UV 复用度分开统计。
- `bake-summary.json`：各批单独的烘焙配方。选择其 `batch_recipes` 中对应批次的 `plan` 对象，按上一级 README 与对应私有原始 PNG 复现。
- `native/` 为初版 40 组工作台；`final-model-frames.json` 为本次独立的 48 组工作台；`live-scenes/` 为实际游戏离线渲染，包括 200% 像素细节。只统计真实两个原生分辨率的配对，不把裁图、模型工作台和联网实战混为一谈。
