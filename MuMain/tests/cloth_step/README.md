# 客户端披风和环境生物的 25 Hz 回归

游戏仍每秒推进 25 个参考刻。传统披风每刻执行调用者原有的五个 5 ms 子步；40 ms 是世界时钟的周期，不是弹簧的一次积分时长。绘制在前、后两个已完成姿态间插值，因此稳定呈现延迟一个物理刻。最多追赶五刻，
不补算长暂停中丢弃的运动。普通平面披风的原材质无光照法线输入；BMD 布料提交插值位置和单位法线。

在仓库根目录准备资源并构建真实客户端：

```sh
cmake -DASSETS_DIR="$PWD/MuMain/src/bin" -DTEMPLATE_DIR="$PWD/MuMain/src/config" -P MuMain/cmake/PrepareAssets.cmake
python3 MuMain/tests/cloth_step/PrepareArchive.py /tmp/mu-cloth-source-oracle
cmake -S MuMain -B /tmp/mu-cloth-off -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON -DENABLE_EDITOR=OFF -DMU_CLOTH_REFERENCE_DIR=/tmp/mu-cloth-source-oracle
cmake --build /tmp/mu-cloth-off --target GenWireSizes
cmake --build /tmp/mu-cloth-off
ctest --test-dir /tmp/mu-cloth-off --output-on-failure
```

然后以新的构建目录和 `-DENABLE_EDITOR=ON` 重复配置、构建与测试。生成归档夹具需要本地 Git 中包含其记录的基线版本；测试不会联网。没有归档时，
可省略 `PrepareArchive.py` 和 `MU_CLOTH_REFERENCE_DIR`，普通时钟、布料、群落测试仍会运行。引擎级原生夹具仅在桌面 Linux 配置注册；独立时钟测试是跨平台的。

- `cloth_fixed_step_native`：10 秒、逐刻所有点的位置和速度、动态骨骼、区间插值、真实 BMD 法线、跨图/瞬移及 2.5 秒卡顿。
- `cloth_archived_25hz`：同一可执行程序链接基线和候选真实求解器（基线仅加只读速度观察器）。固定相同风输入、两个挂载球，在棉布、重型万圣节、曲面橡胶、怒气橡胶四种组合下逐刻比对。
- `boid_fixed_step_native`：调用实际场景的 `MoveBoids`、`MoveFishs`、`MoveMounts`。比较逐刻状态、真实随机调用次数，核对 240 Hz 的显示位置、最短弧角度和显示结束后还原。
- 无商业数据、无实体显卡，没有宣称测到实战帧率。为不让游戏中无关的粒子随机调用依赖显示器刷新率，环境风和群落各用自己的随机流；不保证复制旧版某次全局 `rand()` 的具体序列。

## 混合微基准

```sh
B=/tmp/mu-cloth-off
cd "$B/src"
export LD_LIBRARY_PATH="$PWD:${LD_LIBRARY_PATH:-}"
for hz in 25 60 144 240; do
  "$B/tests/cloth_step/cloth_fixed_step_native" --benchmark "$hz"
done
"$B/tests/boids_step/boid_fixed_step_native" --benchmark
```

混合基准的旧端直接编译固定 main 的原版布料源文件，以及同版逐字提取的邻居转向函数。
每个样本为 40 件 8×8 披风（2,560 个顶点及 80 个骨骼碰撞球）和 200 个移动对象，预热后记录 1,000 个渲染帧、五轮交错运行的中位数。群落生产池上限是 40；
混合夹具用五群各 40 个真实对象调用转向/移动数学，不假称单张地图的 200 个槽或整个场景渲染。25 Hz 行比较相同求解步数；60/144/240 Hz 的收益还包含不再按渲染频率做多余求解。
另一个 200 体基准保持 1,000 个参考刻不变，单独显示群落邻居算法的收益。主线程分配计数包围已预热的混合更新区间，不覆盖驱动、其他线程或测试初始化。
