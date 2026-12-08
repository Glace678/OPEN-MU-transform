# 全分辨率 A/B 图集

每张是 3840×1080 的并排图，不缩放：左侧原版完整 1920×1080，右侧同一摄像机的重建版完整 1920×1080。GitHub 预览可点击下载原尺寸。

## 客户端原生渲染：12 组

实际安装缓存后，走 BMD::Open2 → Animation → Transform → RenderMesh → 游戏纹理/着色器 → RHI 帧缓冲，不是重画或 Blender 转录。这里单独检查角色部件与 NPC，背景不含城镇地图。

| 对照 | 动作 / 帧 | 非背景 IoU |
| --- | --- | ---: |
| [knight-face](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/knight-face.webp) | 1 / 0 | 0.9880 |
| [knight-profile](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/knight-profile.webp) | 1 / 0 | 0.9774 |
| [lion-tabard](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/lion-tabard.webp) | 1 / 0 | 0.9981 |
| [starter-axe](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/starter-axe.webp) | 0 / 0 | 0.9874 |
| [lorencia-smith](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/lorencia-smith.webp) | 0 / 0 | 0.9967 |
| [noria-merchant](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/noria-merchant.webp) | 0 / 0 | 0.9967 |
| [devias-merchant](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/devias-merchant.webp) | 0 / 0 | 0.9957 |
| [lord-helmet](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/lord-helmet.webp) | 1 / 0 | 0.9746 |
| [elf-helmet](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/elf-helmet.webp) | 2 / 0 | 0.9952 |
| [summoner-helmet](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/summoner-helmet.webp) | 3 / 0 | 0.9901 |
| [fighter-helmet](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/fighter-helmet.webp) | 1 / 0 | 0.9883 |
| [mage-casting](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/mage-casting.webp) | 148 / 3 | 0.9955 |

## Blender 4.3.2：41 组

图中直接读取最终 BMD 和 OZJ/OZT。三个无贴图对照用统一灰材质；动作合成图包括实际右手挂点。

| 对照 | 原三角面 | 新三角面 | 轮廓 IoU |
| --- | ---: | ---: | ---: |
| [Dark Wizard / starting outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-01.webp) | 640 | 2,846 | 0.9945 |
| [Dark Wizard / third-stage outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-01.webp) | 665 | 3,024 | 0.9963 |
| [Dark Knight / starting outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-02.webp) | 597 | 2,944 | 0.9965 |
| [Dark Knight / third-stage outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-02.webp) | 791 | 4,536 | 0.9961 |
| [Fairy Elf / starting outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-03.webp) | 598 | 2,716 | 0.9955 |
| [Fairy Elf / third-stage outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-03.webp) | 638 | 2,696 | 0.9983 |
| [Magic Gladiator / starting outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-04.webp) | 666 | 2,972 | 0.9955 |
| [Magic Gladiator / third-stage outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-04.webp) | 949 | 4,622 | 0.9962 |
| [Dark Lord / starting outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-05.webp) | 913 | 4,774 | 0.9954 |
| [Dark Lord / third-stage outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-05.webp) | 1,184 | 6,764 | 0.9934 |
| [Summoner / starting outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-06.webp) | 1,860 | 9,782 | 0.9925 |
| [Summoner / third-stage outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-06.webp) | 1,870 | 9,972 | 0.9905 |
| [Rage Fighter / starting outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-07.webp) | 1,012 | 5,358 | 0.9959 |
| [Rage Fighter / third-stage outfit](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-07.webp) | 1,826 | 10,078 | 0.9975 |
| [Dark Knight / head / front](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-head-front.webp) | 119 | 988 | 0.9928 |
| [Starter character with hand axe / front](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-axe-front.webp) | 645 | 3,420 | 0.9968 |
| [Dark Knight / head / three-quarter](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-head-three-quarter.webp) | 119 | 988 | 0.9940 |
| [Starter character with hand axe / three-quarter](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-axe-three-quarter.webp) | 645 | 3,420 | 0.9975 |
| [Dark Knight / head / profile](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-head-profile.webp) | 119 | 988 | 0.9826 |
| [Starter character with hand axe / profile](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-axe-profile.webp) | 645 | 3,420 | 0.9966 |
| [Lion tabard and belt / chest detail](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-torso.webp) | 120 | 456 | 0.9995 |
| [Starter axe / isolated detail](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/starter-axe.webp) | 48 | 476 | 0.9564 |
| [Locomotion / shared rig A15 F3](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-walk.webp) | 645 | 3,420 | 0.9972 |
| [One-handed strike / shared rig A39 F2](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-attack.webp) | 645 | 3,420 | 0.9966 |
| [Run / shared rig A26 F3](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-run.webp) | 645 | 3,420 | 0.9978 |
| [Riding pose (mount excluded) / shared rig A14 F2](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/knight-ride.webp) | 645 | 3,420 | 0.9951 |
| [Dark Wizard / casting / shared rig A148 F3](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/wizard-spell.webp) | 640 | 2,846 | 0.9961 |
| [Dark Knight / untextured facial structure](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/head-clay-front.webp) | 119 | 988 | 0.9928 |
| [Dark Knight / untextured profile](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/head-clay-profile.webp) | 119 | 988 | 0.9826 |
| [Axe / untextured bevel structure](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/axe-clay.webp) | 48 | 476 | 0.9943 |
| [Lorencia / blacksmith / front](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/lorencia-smith-front.webp) | 730 | 3,489 | 0.9980 |
| [Lorencia / blacksmith / three-quarter](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/lorencia-smith-three-quarter.webp) | 730 | 3,489 | 0.9981 |
| [Lorencia / blacksmith / profile](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/lorencia-smith-profile.webp) | 730 | 3,489 | 0.9990 |
| [Noria / merchant / front](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/noria-merchant-front.webp) | 322 | 1,334 | 0.9974 |
| [Noria / merchant / three-quarter](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/noria-merchant-three-quarter.webp) | 322 | 1,334 | 0.9936 |
| [Noria / merchant / profile](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/noria-merchant-profile.webp) | 322 | 1,334 | 0.9940 |
| [Devias / merchant / front](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/devias-merchant-front.webp) | 576 | 2,504 | 0.9984 |
| [Devias / merchant / three-quarter](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/devias-merchant-three-quarter.webp) | 576 | 2,504 | 0.9987 |
| [Devias / merchant / profile](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/devias-merchant-profile.webp) | 576 | 2,504 | 0.9963 |
| [Ice Queen / monster](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/ice-queen.webp) | 730 | 3,119 | 0.9999 |
| [Red Dragon / monster](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/red-dragon.webp) | 1,100 | 5,056 | 0.9976 |
