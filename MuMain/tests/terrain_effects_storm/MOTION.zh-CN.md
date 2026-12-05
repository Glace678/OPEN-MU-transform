# 原生客户端：两秒跨帧率回归

`NativeMotion.cpp` 复用真实 Linux SDL/OpenGL 客户端的验收入口，不用替身实现粒子、条带、精灵或地形光。夹具使用相同种子、固定出生时间和自行生成的贴图，分别以 30、60、144、240 FPS 及 4.3–34.2 ms 的变帧步长推进两秒。浮点位置容差为 0.002 世界单位，其余连续状态容差为 0.00001；生命状态、条带段数及槽号精确对比。

- **最终候选**：五组在 1 s 与 2 s 的粒子位置、缩放、寿命，闪电位置、亮度、寿命、35 段尾迹和地形灯 RGB 等，记录的最大差为 0。240 FPS 的 369 个被检查的非模拟时点都保有该显示帧应有的动态灯与临时精灵，过期后归零。
- **实际绘制**：使用彩色条带纹理与非零滚动相位；常驻 GPU 路径每组在两次取样均走原生索引绘制，关闭后为零次。两种路径的 20 个 RGB 图块指纹相同（每种帧率各有 2 个粒子与 2 个条带图块）。粒子和 Joint 槽重用纳入测试；把已退役的 35 段 Joint 槽在相距 9,000 世界单位的坐标上重生，不再画出旧轨迹。
- **所有者重生**：相同类型普通特效在同一地址重生，原有粒子下一次模拟退役，同地址新代的粒子仍活跃；两种渲染路径、五组帧率均通过。
- **未改版 `2afded82` 反例**：五组对 30 FPS 的最大单轴位置差为 437.40332 世界单位。1 s 的地形红光在 30 FPS 为 0.875，在 240 FPS 为 0.10417。原版 240 FPS 在 2 s 的条带取样图块无着色，候选版五组均非空。

## 复现

准备两个相同编译配置的 Linux/Ninja 原生客户端构建目录，开启 `BUILD_TESTING=ON` 与 `ENABLE_FRAMEBUFFER_CAPTURE_TESTS=ON`，构建 `Main`。以下从仓库根目录运行；若 Ninja 不在 PATH，可另传 `--ninja /path/to/ninja`。

```bash
probe=MuMain/tests/terrain_effects_storm/run_native_motion.py
MU_NATIVE_MOTION_FRAME_BYTES=1 MU_NATIVE_MOTION_REQUIRE_INDEXED=1 \
  python3 -B "$probe" /path/to/candidate > gpu.log
MU_NATIVE_MOTION_FRAME_BYTES=1 MU_LEGACY_JOINT_STREAM=1 \
  python3 -B "$probe" /path/to/candidate > legacy.log
diff -u <(grep -v MOTION_INDEXED_DRAWS legacy.log) <(grep -v MOTION_INDEXED_DRAWS gpu.log)
python3 -B "$probe" /path/to/baseline --baseline
```

脚本在软件渲染 SDL offscreen 上执行；本结果不是实体高刷显示器、正式服、全部技能或草地、水波的原生实景覆盖。草地和波纹的时步契约另见 [地形测试](../terrain/test_terrain_visibility.cpp)。
