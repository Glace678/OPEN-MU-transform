# 潮汐远征：本机协议和同图人数实测

单独验证三层：「1–500 公式输入和波动」「真实端口接入」「不同普通账号实际建角并同图」。同图验证用原 C# 客户端网络库和普通 Season 6 动作，不需要图形资料，也没有绕过登录。不代表 500 人同时战斗、同时注册或公网/真实数据库性能。

## 真实建角与同图

用 .NET 10 SDK 在仓库根目录构建两项仅测试用程序：

    dotnet build OpenMU/tests/SoloTidesLoopback/Realm/SoloTidesLoopbackRealm.csproj -c Release -p:ci=true -p:NuGetLockFilePath=obj/solo-tides.validation.lock.json
    dotnet build OpenMU/tests/SoloTidesLoopback/Client/SoloTidesLoopbackClient.csproj -c Release -p:ci=true -p:NuGetLockFilePath=obj/solo-tides.validation.lock.json

先跑 10 再跑 500，要求 IPv4 本机 55902 空闲：

    python3 OpenMU/tests/SoloTidesLoopback/run_local.py --count 10
    python3 OpenMU/tests/SoloTidesLoopback/run_local.py --count 500

运行器只起临时内存服务器（固定 `127.0.0.1:55902`），生成测试专用密码和各自独立的普通账号，不读取真实账号或数据库；结束后关闭测试进程。服务器用首启的真实 S6 配置、真实 `GameServer`、`LoginServer`、角色建档与地图；公会、好友和无关事件外部服务不连接。客户端用仓库原网络库，经真实生产顺序逐个完成登录、角色列表、新建黑骑士、选角、地图加载确认，并有生产角色数据、M 菜单权威报价和视野 NPC 包。已进入的客户端保持连接，服务器用真实在场角色索引采样同图人数。`joinMs` 是从首个客户端开始到全部完成进入的总时间（不含建服和构建）；`holdMs` 是客户端无断线的完整保持时间。`sampledHoldMs` 统计第一次至最后一次完整地图人数的间隔，约有百毫秒采样差。两边必须通过；短跑目标为 7 秒，100 人以上为 35 秒。

此前用同一普通流程实测了 1、10、50、100 和 500 个不同普通账号。1 个普通客户端也直接进入了实际 Startup 演示服。500 个客户端依次登录、建角、入图，早到的保持连接；每名登录者有合计 215 毫秒的刻意等待以复现普通界面交互，所需时间不是登录吞吐率。2026-12-03 UTC，首次临时脚本全数入同一张图；仓库夹具再次确认了 `joinMs=125191`、`entered=500 largestMap=500 admitted=500`、`holdMs=35043`、`sampledHoldMs=34927`。

已确认两项边界。一次早期的 8 个客户端并行建角色试跑只有 5 个完成，其余未收到建角回包；原因未定位，正式验证采用顺序登录，不承诺同时创建 500 个角色。500 人回合的第一版夹具在客户端集中断开网络连接时立即调用真实 `GameServer.ShutdownAsync`，超过 45 秒未正常返回，临时进程被测试运行器清理；这个结果不抵消此前的 500 人同图保持事件，也不能被另一条正常关服路径当作已修。当前夹具专门在断开后等待真实角色和连接都归零，再进行关服，可将登录、同图保持、正常排空分开追踪。独立复核可在本机把关服重新安排到首次 `SOLO_TIDES_MAP_ROSTER_HELD` 的采样时点，比较默认潮汐与关闭潮汐的相同流程，排查服务端同时退场和停止的交互。

最终仓库版工具另一次通过完整双向验收：500 人用 118.321 秒逐个入同一实际地图实例，客户端无异常断开 35.056 秒，服务器连续采样全员同图 35.022 秒；在客户端断开后 1.465 秒观察到连接与地图名册均排空，**排空后**调用关服，两端退出码都为 0。10 人复跑为 2.834 秒入图、客户端保持 7.008 秒、服务端保持 6.930 秒、排空 0.100 秒。这不是立即关服的复测，不能证明并发退出和立即关服的交互已解决。

这些结果不是正常战斗、移动、低带宽、长期性能，也不包括正式客户端画面。数值函数和地图本地奖励另由实际代码路径单独校验。

## 生产 Startup 的纯连接检查

1. 从 Release 构建 OpenMU Startup，在包含 appsettings.json 的输出目录启动一次临时游戏服。用 `-demo -solo -autostart -version:season6 -gameservers:1 -testaccounts:false -adminpanel:disabled -resolveIP:127.0.0.1`，令 `OPENMU_BIND_ADDRESS=127.0.0.1`、`ASPNETCORE_URLS=http://127.0.0.1:0`。若发行配置检查 PostgreSQL 相关环境变量，只用无意义占位串；这个演示不读写 PostgreSQL。
2. 等游戏服监听 55901 后执行 `python3 OpenMU/tests/solo_tides_loopback_admission.py --count 500 --hold 6`。脚本只连接 IPv4 本机，不登录、不发送游戏动作；每个 socket 校验真实 S6 `GameServerEntered` 12 字节欢迎包，短时保持后关闭。
3. 停掉本机独立演示进程。不得把目标换成线上服务器。

2026-12-03 UTC：.NET 10.0.404 Release 的 Startup 构建 0 错误；演示服收到 1、100、250、500 个欢迎包，最后阶段新增 250 个约 1.05 秒，达到 500 后保持 6 秒。游戏资源不在仓库，没有用图形客户端复测菜单、同屏或完整通关。
