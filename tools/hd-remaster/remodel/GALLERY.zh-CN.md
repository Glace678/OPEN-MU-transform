# 全分辨率 A/B 图集

每张原始对比图为 3840×1080 并排画幅（不缩放：左侧原版完整 1920×1080，右侧同一摄像机的重建版完整 1920×1080）。并排渲染 WebP 大图已移出 Git 版本控制，可通过同目录 `gallery.py` 与 `native_frames.py` 在本地输出目录生成；下表完整保留全部 53 组实测几何与 IoU 指标。

## 客户端原生渲染：12 组

实际安装缓存后，走 BMD::Open2 → Animation → Transform → RenderMesh → 游戏纹理/着色器 → RHI 帧缓冲，不是重画或 Blender 转录。这里单独检查角色部件与 NPC，背景不含城镇地图。

| 对照 | 动作 / 帧 | 非背景 IoU |
| --- | --- | ---: |
| knight-face | 1 / 0 | 0.9880 |
| knight-profile | 1 / 0 | 0.9774 |
| lion-tabard | 1 / 0 | 0.9981 |
| starter-axe | 0 / 0 | 0.9874 |
| lorencia-smith | 0 / 0 | 0.9967 |
| noria-merchant | 0 / 0 | 0.9967 |
| devias-merchant | 0 / 0 | 0.9957 |
| lord-helmet | 1 / 0 | 0.9746 |
| elf-helmet | 2 / 0 | 0.9952 |
| summoner-helmet | 3 / 0 | 0.9901 |
| fighter-helmet | 1 / 0 | 0.9883 |
| mage-casting | 148 / 3 | 0.9955 |

## Blender 4.3.2：41 组

图中直接读取最终 BMD 和 OZJ/OZT。三个无贴图对照用统一灰材质；动作合成图包括实际右手挂点。

| 对照 | 原三角面 | 新三角面 | 轮廓 IoU |
| --- | ---: | ---: | ---: |
| Dark Wizard / starting outfit | 640 | 2,846 | 0.9945 |
| Dark Wizard / third-stage outfit | 665 | 3,024 | 0.9963 |
| Dark Knight / starting outfit | 597 | 2,944 | 0.9965 |
| Dark Knight / third-stage outfit | 791 | 4,536 | 0.9961 |
| Fairy Elf / starting outfit | 598 | 2,716 | 0.9955 |
| Fairy Elf / third-stage outfit | 638 | 2,696 | 0.9983 |
| Magic Gladiator / starting outfit | 666 | 2,972 | 0.9955 |
| Magic Gladiator / third-stage outfit | 949 | 4,622 | 0.9962 |
| Dark Lord / starting outfit | 913 | 4,774 | 0.9954 |
| Dark Lord / third-stage outfit | 1,184 | 6,764 | 0.9934 |
| Summoner / starting outfit | 1,860 | 9,782 | 0.9925 |
| Summoner / third-stage outfit | 1,870 | 9,972 | 0.9905 |
| Rage Fighter / starting outfit | 1,012 | 5,358 | 0.9959 |
| Rage Fighter / third-stage outfit | 1,826 | 10,078 | 0.9975 |
| Dark Knight / head / front | 119 | 988 | 0.9928 |
| Starter character with hand axe / front | 645 | 3,420 | 0.9968 |
| Dark Knight / head / three-quarter | 119 | 988 | 0.9940 |
| Starter character with hand axe / three-quarter | 645 | 3,420 | 0.9975 |
| Dark Knight / head / profile | 119 | 988 | 0.9826 |
| Starter character with hand axe / profile | 645 | 3,420 | 0.9966 |
| Lion tabard and belt / chest detail | 120 | 456 | 0.9995 |
| Starter axe / isolated detail | 48 | 476 | 0.9564 |
| Locomotion / shared rig A15 F3 | 645 | 3,420 | 0.9972 |
| One-handed strike / shared rig A39 F2 | 645 | 3,420 | 0.9966 |
| Run / shared rig A26 F3 | 645 | 3,420 | 0.9978 |
| Riding pose (mount excluded) / shared rig A14 F2 | 645 | 3,420 | 0.9951 |
| Dark Wizard / casting / shared rig A148 F3 | 640 | 2,846 | 0.9961 |
| Dark Knight / untextured facial structure | 119 | 988 | 0.9928 |
| Dark Knight / untextured profile | 119 | 988 | 0.9826 |
| Axe / untextured bevel structure | 48 | 476 | 0.9943 |
| Lorencia / blacksmith / front | 730 | 3,489 | 0.9980 |
| Lorencia / blacksmith / three-quarter | 730 | 3,489 | 0.9981 |
| Lorencia / blacksmith / profile | 730 | 3,489 | 0.9990 |
| Noria / merchant / front | 322 | 1,334 | 0.9974 |
| Noria / merchant / three-quarter | 322 | 1,334 | 0.9936 |
| Noria / merchant / profile | 322 | 1,334 | 0.9940 |
| Devias / merchant / front | 576 | 2,504 | 0.9984 |
| Devias / merchant / three-quarter | 576 | 2,504 | 0.9987 |
| Devias / merchant / profile | 576 | 2,504 | 0.9963 |
| Ice Queen / monster | 730 | 3,119 | 0.9999 |
| Red Dragon / monster | 1,100 | 5,056 | 0.9976 |
