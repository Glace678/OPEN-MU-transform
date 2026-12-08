# 全域高清美术：贴图配准与烘焙

这里只提交脚本与验证，**不要提交原版素材、生成参考图或可安装贴图包**。工具不改动原版 `Data`，也不自动请求生图服务或上传文件。

## 安装六域扩充版与兼容性

必须搭配本分支编译的 **Rebuilt-v2 客户端**和对应原版 `Data`。现有不带 v2 支持的主线及仅支持 Rebuilt-v1 的旧客户端均忽略 `Data/HDCache/Rebuilt-v2`；它们仍可使用原资源，不能显示本次成品。v2 客户端仍可读取旧 v1 格式。可在本 PR 的 Windows x64 MSVC CI 通过后，从同一次运行下载 `mu-client-windows-x64-msvc`，其中只有程序与必要依赖，不含原版游戏数据。把程序文件放到已有对应版本的客户端；保留自己的 `Data` 与 `config.ini`。

从私有资料空间下载两个 `MU-HD-v2-install-*.zip` 安装卷、`packages.json` 与 `overhaul_package.py`，关掉客户端，在下载目录运行：

```sh
python overhaul_package.py install packages.json "已有原版 Data 的客户端根目录"
```

可选参考卷不参与安装，可用完整 `verify packages.json` 检查。程序先校验分卷 SHA-256、逐资产 SHA-256 与本地原文件大小/CRC32，再原子地发布新目录。卸载时关闭客户端、移走 `Data/HDCache/Rebuilt-v2`，不动原版与 v1。手工安装可解压两个卷中各自完整的目录树，安装前仍建议核验。

扩充版是完整的一套替换资源，不需要初版卷，也不要混用两个版本的同名分卷。保留自己的 `config.ini`；若曾关闭高清，在 `[Render]` 段打开 `HDRemaster=1`。

## 客户端加载契约

- 扩展 `Player`、`NPC`、`Item`、`Monster`、`World1..99`、`Object1..99`、`Interface`、`Logo`、`Skill`、`Effect` 的已知 BMD/OZJ/OZT 路径。优先 v2，同一资源缺 v2 可使用 v1；找到但损坏的替换不降级到另一 HD 版本，直接回退原版。模型匹配共享 Player 骨架；空间包外的资源不被替换。
- GPU 上限按实际分配的补齐尺寸检查，贴图的 legacy 逻辑基准保留原值。只有等比 2 的幂升采样维持布局；3D 资产用 mipmap 和设备支持的各向异性，UI、登录分区与技能图走不带 mip 的 2D 采样。动态字与徽记由原客户端生成，不被覆盖。
- 后台预热最多存 48 MiB / 512 个已验内容。前台领取时不等预热锁；旧程序化缓存启用预热时不在前台生成或写盘。没有预热命中的已安装资源，现有客户端 API 仍在首次加载时同步读包/解码并提交 GPU；这里不承诺整个游戏或跑图零卡顿。请在客户端退出后安装或切换素材版本。

## 本次覆盖

最终扩充版有 **1,445 个覆盖项**：1,324 个 Blender 保形模型，121 张纹理（112 张真实生图通过配准 + 9 张确定性）。138 张独立生图原始 PNG 已登记，26 张未通过而保留原版；另有一把剑在原生 A/B 中明显变暗，撤销了模型替换。选做素材覆盖六大美术域，不等于全游戏逐张重绘。

| 美术域 | 真生图入包 | 非生图材质 | Blender 细化模型 |
|---|---:|---:|---:|
| Player | 22 | 1 | 435 |
| NPC | 24 | 1 | 86 |
| Item | 9 | 2 | 136 |
| Monster | 17 | 5 | 282 |
| World / Object | 17 | 0 | 385 |
| Interface / Logo / Skill / Effect | 23 | 0 | 0 |

对用户已提供的 3,579 个原版按相对路径逐项比对 SHA-256，均与 Mutizens/MuMain `f2ccba9c` 的原版数据完全一致，因此用该完整版本补齐原先未上传的六类目录。完整数据可寻址 12,754 项，包括 49 个 World 与 48 个 Object 目录。各批次验证清单口径与实测汇总见[证据汇总说明](evidence/README.zh-CN.md)（原始 `source-match.json`、`models.csv`、`textures.csv`、`art-references.csv` 已移出 Git 版本控制，可通过下文烘焙脚本在本地输出目录生成）。

- 22 张平铺实物贴图在编码回读后 C0/C1 都为 0；13 张加法贴图在两个解码器的源掩膜区峰值都为 0。具体结果见逐资产清单。
- [原生模型工作台](evidence/native/README.zh-CN.md)：除初版 40 组双分辨率对照外，最新主线集成构建另跑 48 组、每组双分辨率共 192 张原帧（本地输出 `final-model-frames.json`），核实 39 个不同生图纹理实际上传并渲染。
- [实际离线游戏场景](evidence/live-scenes/README.zh-CN.md)：实际登录/创角、勇者大陆/仙踪林/冰风谷等地图、背包、冰后与技能光效；保留同机位 1080p、1440p 原帧及 200% 像素细节。使用客户端执行真实离线渲染，不是联网战斗、实体显卡性能验收，不代表每张地图和每个套装均改完。

## 构建

需 Python 3.11+、NumPy、Pillow 11+，`libturbojpeg` 用于发光和无缝 JPEG 的客户端解码回读；在系统外安装时可以把动态库路径设为 `MU_HD_TURBOJPEG`。Blender 检验固定 4.3.2。

先把原版贴图解码为平面 UV 图；生图时明确禁止重新构图、缩放局部、移动 UV 岛或补画符号。直接把生图工具得到的一手 PNG 放在私有参考目录，保存同样的布局及纵横比。若工具裁切、拉伸或自动加边，不要假装已配准，重新生成或接受保留原版。

`plan.json` 为参考文件名（不含 .png）到资产记录的映射。例如：

```json
{
  "figure-face": {
    "path": "Player/ExampleFace.OZJ",
    "source_sha256": "<源文件的64位十六进制 SHA-256>",
    "tool_provenance": "OpenAI built-in ImageGen",
    "scale": 4
  },
  "spell": {
    "path": "Effect/ExampleSpark.OZJ",
    "additive": true
  },
  "masonry": {
    "path": "Object1/ExampleWall.OZJ",
    "tileable": true
  }
}
```

只有能以输入工具调用和原始 PNG 对证的记录才可设置该 `tool_provenance`。未注明来源的有效参考可以烘焙，但统计为 `reference-registered`，不能计为本次生图。艺术资产仍需逐条人工验色与客户端验收，色差和掩膜测试不等价于整游戏主观还原完成。

针对生图工具只接受方图的细长 UI 图集，先把原图整个画布明确缩放到方形，编辑时不得裁边或重新构图，再在计划中登记 `"guide_layout": "source-squeezed-square"`。烘焙器在原图比例下反向映射参考图，按相同留出样点、颜色和 UV 门槛检查；SHA-256 仍取原始生图 PNG 的字节，不取后处理图。不得给一个随意裁切的方图补写此标记。边缘本身很锐利的普通 Interface 贴图可选 `"source_texel_anchor": true`：按原始 texel 平均色做有界修正；OZT 只修正完全不透明的覆盖区域，Alpha 与所有半透明覆盖的原值保留。加法和环形平铺材料不能选用此修正。

```sh
python tools/hd-remaster/overhaul/bake.py \
  --data private/original/Data --plan private/plan.json \
  --references private/imagegen --output private/baked --evidence private/evidence

blender -b -t 2 --factory-startup --python-exit-code 1 \
  --python tools/hd-remaster/overhaul/blender_uv_bake.py -- \
  --data private/original/Data --plan private/plan.json \
  --out private/evidence/blender-uv-bake.json --key figure-face
```

`private/baked` 相对于 `Data`，保留精确原始路径拼写。建议使用全新的输出根，避免误打包以前的资产；重新运行可使用 `--prune` 清理同一计划中已不再通过的路径。无已验收参考时默认不输出替代贴图；选择 `--baseline` 可另做确定性保真版本，明确计为 `deterministic`，而非生图。仅在确实要做大体量基线时使用 `--all-textures`。对 2x/4x/8x/16x 采用统一的原图整数倍率，不插值改变宽高比；输出可能因为旧显卡/POT 边界约束降档。

## 守门条件

- BMD 贴图按模型真实贴图槽解析。原始 UV 在 GPU 的 POT 边界上寻址，即使容器是 NPOT；掩膜在原始 texel 中心采样，避开 UV 岛外和接缝。Blender 文件可使用 Cycles CPU 真正烘出覆盖图，再与烧制器允许编辑的原 texel 核对。
- 局部位移是参考图到原图的配准，不搬动原图。候选区域用未参与配准的样点复核，偏移最大 3 个原始 texel。最终只在安全区域混入生成图的受限高频明度，锁住原色度、原 texel 平均和原 Alpha。没有经确证落盘的生成分量就不统计。CSV 包含与同设置未用参考的反事实编码对比、参考和输出 SHA、拒收原因。
- 标记 `tileable` 的资产必须是 POT；在烘焙时融合两端并匹配首尾两行/列和一阶差分。对 JPEG 同时严格检查 Pillow 与 MuMain 所用 libturbojpeg FASTDCT 的解码结果。无法满足 C0/C1 则不出包。绝不把有旧 POT 黑边的 NPOT 资源偷偷改为平铺。
- 已认定走加法混合的 OZJ 的黑掩膜来自原图 <=3 的 RGB 峰值，复制到原比例像素。用独立 RGB JPEG 量化并同时验证两条实际解码路径；若面临黑边或修改超过 3.5% 发光能量，拒收。仅凭文件名不是所有动态装备发光的完备枚举，制包者应用 `additive` 覆盖走过客户端混合路线的其余资产。OZT 保留原有 Alpha 语义，采用预乘式重采样后恢复直通道并进行受限白边去污。

输出清单有 `textures.csv`、`art-references.csv`、`texture-summary.json` 和 `uv-coverage.json`。Blender 的检查只声称检查实际运行的样本，不能作为全游戏场景实帧替代品。

```sh
python -m unittest discover -v -s tools/hd-remaster/tests -p test_overhaul_bake.py
```
