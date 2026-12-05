# OPEN-MU 本地角色高清重制

**新版：离线真 3D 高模与美术包**。安装、53 组原版/重建实帧和全量通过日志见[角色、装备与 NPC 重建说明](remodel/README.zh-CN.md)。下述旧运行时流程是不装美术包时的回退。

**普通玩家只需更新客户端并启动游戏。** 你的原始 `Data/Player`、`Data/Monster`、`Data/NPC` 保留在本机，不用上传，也不用安装 Python、Blender 或模型服务。客户端把派生数据写到 `Data/HDCache/`，不会改写原模型和贴图。首次遇到资产时会增加 CPU 和磁盘开销；后台还有一个低优先级线程逐步补齐尚未加载的资源。

## 客户端开关

```ini
[Render]
HDRemaster=1
HDRemasterTextureScale=4
HDRemasterPrewarm=1
```

默认值就是上面三项，旧配置没有这些键也生效。想切回原版时，把**正在使用**的 `config.ini` 中的 `HDRemaster` 改为 `0`，退出重开游戏；这不删除缓存。如果电脑的显存或磁盘空间紧张，可设倍率为 `2`，或用 `HDRemasterPrewarm=0` 只处理实际加载的角色。不需保留缓存时，先退出客户端，再仅删除 `Data/HDCache`。不要删原版三个目录。缓存不可写时，仍可在内存使用高清结果；无法安全转换的资产走原版加载器。无法由原版加载器读取的损坏输入不会被工具伪造补齐。

启用范围按路径组件和扩展名判断，不按文件名子串猜测。大小写和斜杠方向都兼容。`Data/Interface/Face.OZT` 不会因为与人物贴图同名而开启重制、mipmap 或改用线性采样。无需联网，既不下载官方素材，也不上传资源。

## 三种路径，按目的选择

| 目的 | 命令/输出 | 注意 |
| --- | --- | --- |
| 正常运行 | 直接启动新版 `Main.exe`。 | 共享 C++20 曲面/贴图内核，按需加载并自动预热。 |
| 导出标准游戏文件 | `MuHDRemaster --input "D:\MU\Data" --output "D:\MU-HD-Export" --scale 4` | 输出是独立、全新的覆盖目录，不是完整游戏。不要把导出路径放进原 Data。 |
| 离线、美术审查与对比图 | `python3 tools/hd-remaster/remaster.py run --data /games/MU/Data --out /work/hd-run-01 --probe /build/bin/mu_hd_asset_probe` | Blender 4.3.2 + CPython 3.12，要求生成真实图并做逐文件验收；不跳过缺失素材。 |

**导出后不要二次细分。** 如果确实要把离线产物安装到另一份游戏副本，先备份该副本，然后在该副本使用 `HDRemaster=0`。日常使用只需第一种方式，无需把缓存内容复制回 Data。

### 运行期与原生 CLI 的共同契约

- **网格。** `BMDHDRemaster` 解析真实 0x0A / 0x0C 布局；加密载荷长度为小端 4 字节。在骨骼静止姿态把局部顶点/法线变换到统一空间；只在原三角形上做采样，再用所属骨骼的逆矩阵返回。位置采用三次 Bézier PN patch，法线采用二次 patch，依据 [Vlachos 等人的原论文](https://doi.org/10.1145/364338.364387)。顶点保持原位，不减少骨骼或修改动画。骨架/动作原始字节、网格槽序、贴图名、材质索引不改动。
- **接缝。** 开口、非流形边、硬边、程序布料和已知按顶点编号驱动的波纹作保护。光滑的同位 UV 缝共享曲面几何，不混用两侧 UV。姿态允许的跨骨点按最大重心归属，并列取较小骨号；只靠平局规则可避免两边选不同骨，却**不能证明大幅度弯曲时不拉扯**。不能证明运动等效或存在运行时骨骼覆盖的跨骨原面会保留，不强行凑面数。
- **预算。** 足够小的低模光滑面可达 3 阶、9 个子面；较密区域用 2 阶、4 个子面，必要时再降阶。受保护的边界过渡面不承诺固定倍率。按每网格 12,000 顶点/法线、24,000 三角形及有符号 16 位 UV 实际上限验算；不能把 36,000 个 UV 塞进这个二进制字段。大型合法旧模型在 CPU 渲染/平面阴影通路分批提交，原件已有的复杂度不会被工具靠删面削低。
- **贴图。** OZJ 前 24 字节后是 JPEG，保持 `Components=3`；输出 JPEG 为 Q96、4:4:4。基于局部梯度判定方向，对微弱 JPEG 块边去块并限制锐化到原邻域数值范围，不生成纹样。对黑底做低电平保护：烘焙后独立解码测量；游戏加载高清 JPEG 后还会按原图黑区恢复确切黑值。任意 JPEG 都是有损格式，不承诺每个像素或直方图完全一致。OZT 前 4 字节后为未压缩、左下原点的 BGRA32 TGA，保留 `Components=4`；预乘 Alpha 插值避免把透明区脏色拉进羽毛/发丝，边缘外扩不改变 alpha。非 2 的幂的图等比放大，客户端补齐至 2 的幂，保持 UV 比例，不拉伸。
- **GPU。** 软件上限 4096，与 GPU 的 `GL_MAX_TEXTURE_SIZE` 取较小者；放大结果已达设备预算则不再放大。高清 3D 贴图才建 mip 层，并在支持时开启各向异性采样。缓存内存计数是 64 位，基础层 RGBA8 字节与材质的“3/4通道”独立；该值不是整块显卡所有应用的实测显存。
- **磁盘。** 相对路径、原始字节指纹、共享 Player 骨架字节（装备）、算法版本、倍率和尺寸上限共同生成 64 位键。缓存头校验长度、原件指纹和载荷指纹；损坏或过期重算。唯一临时文件写完再原子更名。同进程相同键并发只计算一次；不同进程可重复计算但不会读到半个缓存。哈希用于本地缓存一致性，不是发行包签名。没有“改写原版后再备份回来”的步骤。

### 原生导出与 Linux 真加载器

按照 [MuMain 原有构建说明](../../MuMain/README.md) 安装客户端工具链。原生 CLI 不依赖显示器、Blender 或原始商业素材来编译，运行它时提供本机的三个目录：

```sh
cmake --build <已配置的客户端构建目录> --config Release --target MuHDRemaster
MuHDRemaster --input "/games/MU/Data" --output "/work/export-01" --scale 4 --max-size 4096
```

输出保留大小写、版本和非目标伴随文件；目录必须不存在，且不能和原件互相嵌套。遇到无效输入不会发布半成品。终端报告模型数、贴图数、改变的文件和纹理倍率。这个导出与游戏使用**同一** C++20 重制内核；只扫描三类目录，不修改外部地图目录及 UI。

Linux 工程可选 `-DMU_BUILD_HD_ASSET_PROBE=ON`。它实际调用 `BMD::Open2`、`CGlobalBitmap::LoadImage` 及底层 TurboJPEG/TGA、Mesa/OpenGL 上传和卸载。用 `--stock` 验收离线产物本身，避免重复处理：

```sh
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 /build/bin/mu_hd_asset_probe --stock /work/export-01
```

### Blender 美术复核

```sh
python3 -m venv .venv
.venv/bin/pip install -r tools/hd-remaster/requirements.txt
.venv/bin/python tools/hd-remaster/remaster.py scan --data /games/MU/Data
.venv/bin/python tools/hd-remaster/remaster.py run --data /games/MU/Data --out /work/hd-run-01 \
  --probe /build/bin/mu_hd_asset_probe --blender blender --jobs 2 --max-size 2048
```

这条可选 Python/Blender 路径是**更保守的离线几何策略**，不是声称和原生 PN 输出逐字节相同。验证程序维护契约而不相信生成方的自报数字。`--pilot-only` 只烘焙并审查一个真实样本；完整模式先验证样本，再处理全部。默认保留每类的原文件、目录和伴随文件；逐槽审计素材实际路径，旧客户端中的混沌城堡、攻城、坐骑等可能还引用 `NPC`、`Object31`、`Item` 或 `Skill` 材质，只有实际解析到的外部贴图才额外备份及转换。缺失/大小写冲突会报出对应文件，不会用别的目录下的同名图冒充。`run` 的输出目录默认只限当前本地用户，原件与派生数据均不应提交到公开 Git。

- `Original/`、`original-sha256.json`：逐文件 SHA-256 校对的私有备份。
- `pilot-review/index.html`：实际选中样本的初检。默认样本表覆盖多个男女职业五件套、三名 NPC、五只怪（含冰后、红龙）；`compare.py --write-default-manifest roster.json` 导出可编辑清单。自定义版本可用 `--manifest roster.json` 选择真实存在的代表资产。
- 运行输出目录中 work 下的 contract-full.json（生成物）、`material-links.json`、`assets.json`、`output-sha256.json`：逐文件校验、材质解析、各类平均面数/尺寸与摘要。
- `comparisons/index.html`：同光照、同动作、同机位的着色和线框对照。三通道不等于全部加法混合。只有清单显式标记的槽位（例如样机 B 的 `"additive_meshes":{"model":[1]}`）按加法发光显示：黑底透出后景，亮部保留。其余 RGB 保持普通材质，OZT 仍用 Alpha。Alpha 剪影、中心、尺寸和整体色偏有数值门槛；这不是人工美术签收，也不是客户端中的强化流光、粒子或攻城帧率实测。
- 所有门槛通过才发布新的 `Data/` 覆盖目录。失败时看 `status.json` 及 `work/` 对应日志；完整记录保留在本地，换用新输出路径重跑。

## 自包含的工程证据（不是原版游戏画面）

A 有三件独立装甲、两处真正开放的拼接环口、球面头盔与直角板肩；B 是三材质、黑底发光及透明翼孔的运动量具。这些字节由测试构造器生成，仅用于证明数学、磁盘、图像与加载契约。完整八张前后图见[联图](tests/fixture-evidence/TEST-FIXTURE-A-B-contact-sheet.png)，完整数值见[实测 JSON](tests/fixture-evidence/TEST-FIXTURE-A-B-metrics.json)。

| 量具实测 | 结果 |
| --- | --- |
| A 两处模块接缝，四关键帧共 96 个对应点 | 最大间距 0；逐侧重制前后共 384 条开环边全部只有一个相邻面。只测封闭件，最大体积变化为 0.910% |
| A 球面头盔／板肩 | 帽面 640 → 5,632 面，相邻面法线跳变 P95 10.40° → 6.96°；24 条板肩折痕保持 90°，与原平面的最大偏移为 0 |
| B 躯干光滑区 | 288 → 2,592 个三角形（9×） |
| 发光与透明 | 122,880 个黑底采样像素全部严格 RGB=0；561 个外扩边缘像素颜色正确、576 个孔内像素完全透明 |
| 标准样机缓存 | 冷构建/写入 13 项；独立进程热测 3 命中、0 重建；损坏载荷、原贴图与共享骨架变化分别能触发重建 |
| Blender 4.3.2 CPU | 原/高清、静止/大幅弯曲、贴图/线框，共 8 张同机位 1920×1080 对照图；两组中最小剪影重合率为 99.538% |

Linux editor-OFF CI 会保留约两周的 `mu-hd-articulated-fixtures-1080p` 下载包（8 张全尺寸 PNG、静态查看页和量化报告，无游戏素材）。本地可按[复现命令](tests/fixture-evidence/README.md)指定 `--full-hd --keep <新目录>`。

工程允许在没有商业素材的 CI 验证上述样机，而不是虚报处理过所有原版职业/Boss。商业客户端的实际数千个文件来自玩家本地；没有其数据时，不宣称已验证其全量美术效果、实际显存驻留或几十人同屏的帧率。
