# 真 3D 角色重建：安装、结果与复验

这不是运行时多抹一次平滑。此流程离线生成含新顶点、骨骼节点、法线、UV 和三角面的 BMD，以及原生 OZJ/OZT。安装美术包后客户端优先用这些成品。**只有本分支程序、没有美术包，仍是旧的保守高清流程。**

[完整 53 组对照](GALLERY.zh-CN.md) · [网格逐文件](evidence/models.csv) · [贴图逐文件](evidence/textures.csv) · [模型→贴图依赖](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/dependencies.csv) · [安装包清单和 SHA-256](evidence/packages.json)

![剑士的脸，经原生游戏着色器绘制](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/knight-face.webp?raw=true)

![新手狮纹与腰扣，经原生游戏着色器绘制](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/native/lion-tabard.webp?raw=true)

## 交付实数

| 范围 | 模型 | 原三角面 | 新三角面 | 倍率 | 贴图 | 2K 注册参考 |
|---|---:|---:|---:|---:|---:|---:|
| Player | 477 | 125,198 | 857,781 | 6.85× | 545 | 15 |
| NPC | 99 | 88,668 | 449,299 | 5.07× | 231 | 3 |
| Item | 527 | 120,090 | 824,962 | 6.87× | 743 | 1 |
| Monster | 341 | 333,538 | 1,700,417 | 5.10× | 603 | 1 |
| 总计 | 1,444 | 667,494 | 3,832,459 | 5.74× | 2,122 | 20 |

七个职业的五部位组合（头、躯干、腿、手、脚）落在目标的 4–8 倍区间。独立极小武器不强行套同一倍率，例如手斧 Axe01 从 48 到 476 面，剑士头部件从 119 到 988 面。程序从不靠移动共享关节或把原装备接缝焊死来凑数。

| 职业 | 新手全套：原 → 新（三角） | 进阶全套：原 → 新（三角） |
| --- | --- | --- |
| 魔法师 | [640 → 2,846（4.45×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-01.webp) | [665 → 3,024（4.55×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-01.webp) |
| 剑士 | [597 → 2,944（4.93×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-02.webp) | [791 → 4,536（5.73×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-02.webp) |
| 弓箭手 | [598 → 2,716（4.54×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-03.webp) | [638 → 2,696（4.23×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-03.webp) |
| 魔剑士 | [666 → 2,972（4.46×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-04.webp) | [949 → 4,622（4.87×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-04.webp) |
| 圣导师 | [913 → 4,774（5.23×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-05.webp) | [1,184 → 6,764（5.71×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-05.webp) |
| 召唤师 | [1,860 → 9,782（5.26×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-06.webp) | [1,870 → 9,972（5.33×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-06.webp) |
| 格斗家 | [1,012 → 5,358（5.29×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/class-07.webp) | [1,826 → 10,078（5.52×）](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/tier3-07.webp) |

- 2,122 张材质中，1,633 张为 1024²、20 张为 2048²。其余保留原矩形/非 2 幂长宽比例，上传时由引擎补齐，不把它们拉成方形。并非每张贴图都做了人工绘制；20 张按原 UV 注册的生图参考覆盖七职业、三地 NPC、手斧和一只怪物，其余采用原图、多尺度锐化、表面材质合成和可解析槽位的 AO/曲率。共 2,644 个几何烘焙贡献。所有 354 张 RGBA 图都与原 Alpha 的预乘重采样结果逐像素相同；在有完整黑芯块的 1,055 张 RGB 图上，JPEG 回读的受保护黑块峰值为 0。
- 网格生成了 1,063 个 UV 定位的面部控制点、194,384 个折边控制点、7,098 个发束棱线控制点。满足单刚体且边界开放的独立发片附加了 3,284 个背面和 4,704 个侧边三角面。胸廓、上臂、前臂、指节和腿用不同形状函数；原图无依据处不增加纹章、肩刺、翅膀等装饰。对于原贴图画在头皮上的头发，只沿原岛做体积与发束，不假装自动分离出了独立发丝。
- 跨骨面、原来就失去面积的面、窄到不足以在单精度安全分裂的面，以及六个依赖原始索引的波动/布料槽受到保护。所有旧顶点、旧法线、UV 和外部接口原样保留；新增点有可验证的源三角形重心坐标，只在各自原刚体骨骼空间内产生有界偏移。独立验证观测到各槽包围盒相对原对角线的最大轴向偏差为 **1.10%**。
- 维持原版 BMD 每槽最多 15,000 顶点/法线和 32,767 个可寻址面/UV。实际硬件允许的最大纹理尺寸参与回退；没有改大游戏全局栈数组、强制分配全部素材、修改 UI 或服务器。

## 安装与撤回

1. 先关闭客户端，保留用户自己的原版 `Data`。使用此 PR 构建的客户端。十个独立资源 ZIP 按 Player、NPC、Item、Monster 分组，合计 1,267,168,206 字节；完整安装取齐十份。ZIP 解到**包含 Data 的客户端根目录**，得到 `Data/HDCache/Rebuilt-v1/{player,npc,item,monster}/…mhd`。不要覆盖源文件，也不要安装到 `Data/Data`。
2. 把实际生效的 `config.ini` 中 `[Render] HDRemaster=1`，重启。切回原版：改为 `0` 再重启。卸载：退出后移除 `Data/HDCache/Rebuilt-v1`。不必删除原版或旧的 `HDCache/v1`。
3. 客户端检查路径、原件长度和 CRC32、Player 公共骨架指纹、输出长度/CRC、图片真实头部和设备尺寸。不配套、损坏或设备尺寸不足时回退，不把 CRC 当数字签名；发行包完整校验用清单中的 SHA-256。安装原件及共享骨架有变更时应重启游戏。
4. 原始游戏文件、美术参考与可安装资源包没有上传至公开 Git；该仓库提供代码、逐文件摘要、实渲对比和去路径的验证日志。独立包需用户自己的相符游戏数据。

## 为什么能区分“加载成功”和“偷偷回退”

- [直接读高模日志（3,566/3,566）](evidence/native-baked.txt)：在禁用所有高清钩子的情况下，真实 Open2 / JPEG / TGA / OpenGL 直接打开高模和纹理，逐项核对三角面数或上传后尺寸。
- [安装缓存原生日志（3,566/3,566）](evidence/native-installed.txt)：另复制原版，实解全部十个 ZIP，核对 SHA、ZIP CRC 及 3,566 个不重复记录。重新启用高清钩子并核对同样的逐项结果。用独立的 [损坏/错路径/错原件/设备尺寸回归](../tests/rebuilt_native_contract.py) 检查拒用时的原版回退。
- 原生 12 组从游戏帧缓冲读回，独立测出前景重合率 ≥97.45%；Blender 另 41 组逐张锁定原模的相机、裁切和光照，轮廓 IoU ≥95.64%。角色、动作、视角、三角面及每张数值见[图集](GALLERY.zh-CN.md)及 [Blender](evidence/gallery.json) / [原生](evidence/native/native-frames.json) 数据。
- [全部 1,444 份模型与 2,122 张纹理独立解码](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/binary-by-asset.jsonl)；验证了每份可渲染模型的动作/骨架原始区段逐字节相同，原顶点、绑定、UV 及材质槽保留；[逐骨架逐动作回放](https://github.com/Glace678/OPEN-MU-transform/blob/c430be29fa051a686b348e1b31208b3435b0f916/tools/hd-remaster/remodel/evidence/actions-by-rig.jsonl) 对 1,195 组不同的有效骨架、3,158 个动作序列、23,633 帧求出 1,490,028 个有限刚体变换。共享 Player 有 60 骨、284 个动作、2,766 帧。挂点与公共骨架未改。
- [完整 Linux Release CTest，335/335](evidence/ctest-linux.txt)；[Python/Blender 分环境回归](evidence/python-blender.txt) 包括 47 项单测、发片正反面/侧边、91 个任意关节姿态，以及材质、发光与空白/错位对照图反例。真实素材和造数夹具的证据分开。

## 原始数据的边界

五个原压缩包含 3,589 个文件。在 1,457 个名为 BMD 的文件里，1,444 个含网格；10 个为纯骨架，另外一份无网格动作文件 `Item/dark_05.bmd` 在骨 3 动作 0 原本就有非有限数。两份 `Item/item.bmd` / `Item/Itemtest.bmd` 为数据表，不是模型。这 13 个二进制保持原样；另有 10 个非模型/贴图伴随文件不属于美术包。24 位 `Monster/wolfa02.OZT` 不含透明通道，交付时转为不透明 BGRA32。详见[未重建的源条目](evidence/unmodified.json)。

2,861 条材质路由中，35 个模型涉及 49 条未能仅凭这五包证实的路径（包括同一槽的二次查找、Skill/Object31 目录或依赖先前加载的同名纹理）。[逐条列表](evidence/unresolved-routes.json)。没有用其他目录的同名文件冒充真实绑定，也不把“单独可加载”称为“完整游戏世界无缺图”。本次不是手机实机、城镇多人帧率或所有装备组合的交碰穷举测试。源关键帧相同和单骨绑定不能证明所有可能叠穿组合都不会穿模。

## 从自己的素材复现

环境：Blender **4.3.2**，Python 3.11+，NumPy、Pillow，Linux Mesa/SDL 原生探针。美术烘焙需在 Blender 解释器内也能导入 Pillow（可先运行 `blender -b --python-exit-code 1 --python-expr "import PIL, numpy; print(PIL.__version__)"`）；如果使用官方独立发行包，把 Pillow 安装到该版本自带的 Python 环境。纯几何回归不依赖 Pillow。使用空输出目录；原始目录不可位于输出中。

```sh
P=tools/hd-remaster/remodel
python3 "$P/build.py" --data /path/to/source/Data --out /tmp/rebuilt --references /path/to/references --jobs 4
python3 "$P/verify.py" --data /path/to/source/Data --run /tmp/rebuilt --log /tmp/binary.jsonl --jobs 4
python3 "$P/audit_actions.py" --data /path/to/source/Data --catalog /tmp/rebuilt/source.json --log /tmp/poses.jsonl --jobs 3
python3 "$P/pack.py" --data /path/to/source/Data --run /tmp/rebuilt --out /tmp/zip-parts --part-mib 148
python3 "$P/gallery.py" --original /path/to/source/Data --rebuilt /tmp/rebuilt/Data --out /tmp/renders --publish /tmp/gallery
```

`references/` 中 PNG 路径与源纹理一致，只改扩展名。完整交付使用[20 张参考的 SHA 清单](evidence/art-references.csv)；不传参考也可运行，但结果不等同本次成品。CI 工具链按 [MuMain 现有测试说明](../README.zh-CN.md) 配置，启用 `MU_BUILD_HD_ASSET_PROBE=ON`、`BUILD_TESTING=ON` 和 `MU_HD_VERIFY_AB=ON`。将 ZIP 解压到**一份单独的原版副本**：

```sh
python3 "$P/probe.py" --probe /path/to/bin/mu_hd_asset_probe --run /tmp/rebuilt --source /path/to/original/Data --log /tmp/direct.txt
python3 "$P/probe.py" --overlay --probe /path/to/bin/mu_hd_asset_probe --run /tmp/rebuilt --source /path/to/installed/Data --log /tmp/installed.txt
python3 "$P/native_frames.py" --probe /path/to/bin/mu_rebuilt_native_frame --source /path/to/original/Data --install /path/to/installed/Data --build /tmp/rebuilt --out /tmp/native-frames
```

网格生成采用原三角形的开放环、硬折线与骨骼局部空间；材质 AO 射线与最终细化网格求交，在低模 UV 接收面烘焙后与曲率和微表面合成。离线产物不是西方写实素材替换、运行时生成角色或一般性的贴图放大器。
