# 原生真实场景验收

台架使用同一个 MuMain Linux OpenGL 客户端，按真实客户端路由载入原版登录、创角、勇者大陆、仙踪林、冰风谷、地下城、失落之塔、亚特兰蒂斯和死亡沙漠。城镇 NPC、定格角色、Boss 和技能是**本地布景**，不发登录、加入游戏或战斗数据包。这不是多人/全流程验收。请仅传入自己合法安装的完整原版 Data；本目录没有原版资源。

完成正常的 Linux Release Ninja 构建（包括 src/Main 后），使用构建所需的相同编译器/SDK环境，另行链接：

    python -B tools/hd-remaster/overhaul/scenes/link_linux.py <CMake构建目录> <新证据构建目录>
    python -B tools/hd-remaster/overhaul/scenes/capture.py <安装了Rebuilt-v2的Data> <新输出目录> --exe <新证据构建目录>/Main-scene-proof
    python -B tools/hd-remaster/overhaul/scenes/capture.py <同一个Data> <新复测目录> --repeat-against <上一步输出目录> --exe <新证据构建目录>/Main-scene-proof

额外可用 --scene devias-icequeen（本地冰后／角色／魔法阵）或 --scene lorencia-inventory（本地示例剑与药水、渲染原生背包）。重跑时同样加上相同的 --scene 参数。

如果系统需要设置客户端托管库搜索路径，请在运行时把原构建的 src 目录加入 LD_LIBRARY_PATH。脚本不启动 Ninja 编译，使用已有完整产物，把测试目标、对象、链接映射与依赖列表写到独立输出目录。正常客户端及其源文件不会被改动。PNG 是原生窗口读回，附 SHA-256 与 A/B 像素变化；请用于比较，不把局部离线布景当成真实联网玩法。
