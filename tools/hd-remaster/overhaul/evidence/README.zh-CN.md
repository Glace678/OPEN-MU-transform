# 高清贴图验证证据

这是精选资产的可复核记录，不是全游戏贴图或全场景验收。原版与生成图的位图、高清成品均不在 Git。

- `art-references.csv`：29 张内置生图原始 PNG 的 SHA-256；27 张实际入包，2 张未通过。拒收参考也有据可查，不计为已完成重绘。
- `textures.csv`：27 张受原版 UV 和色彩约束的生图贴图，另有 9 张通过格式检测但非生图的确定性材质。C0/C1 两项均等于 0 的真实 GL_REPEAT 贴图为 4 张；OZJ 加法黑区经 Pillow 和 MuMain libturbojpeg FASTDCT 回读，零峰值为 7 张，含一张生图翅翼。
- `blender-uv-bake.json`：Blender 4.3.2 Cycles 真烘焙验证四大已收到美术域的 6 个**入包**样本。全部允许写入的源 texel 在各自原 UV 覆盖内，岛外命中为 0。包含非二次幂贴图、带 Alpha 翼膜和加法光翼。
- `coverage.json`、`uv-coverage.json`：现有源与实际入包覆盖分开统计。后者包括按可见权重、小纹理和可核实 BMD 复用数评分的优先级矩阵。
- `bake-summary.json`：与私有 PNG 和原版资产绑定的烘焙配方。取 `plan` 对象另存 JSON，按上一级 README 复现；确定性专项样本计划另列。
- 由于没有 `World*`、`Object*`、`Interface`、`Logo`、`Skill`、`Effect` 原版压缩包，不把通路、类型夹具或其他域材质验证算作这些场景的美术交付。
