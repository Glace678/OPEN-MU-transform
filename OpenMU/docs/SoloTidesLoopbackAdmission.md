# 潮汐远征：本机真实接入检查

本检查专门将「500 人输入域的数值验证」与「本机服务端可以接受 500 个连接」分开。后者目前是登录前的 TCP 和生产欢迎包，不是 500 个账号创建角色、在地图移动或同屏战斗。

1. 从 Release 构建 OpenMU Startup，在包含 appsettings.json 的输出目录启动一次临时游戏服。用 `-demo -solo -autostart -version:season6 -gameservers:1 -testaccounts:false -adminpanel:disabled -resolveIP:127.0.0.1`，令 `OPENMU_BIND_ADDRESS=127.0.0.1`，`ASPNETCORE_URLS=http://127.0.0.1:0`。某些发行配置仍会检查 `OPENMU_DB_ADMIN_PASSWORD`、`OPENMU_DB_CONFIG_PASSWORD`、`OPENMU_DB_ACCOUNT_PASSWORD`、`OPENMU_DB_FRIEND_PASSWORD` 与 `OPENMU_DB_GUILD_PASSWORD`；仅给演示进程使用任意占位串，不需要连接或读写 PostgreSQL。
2. 等游戏服监听 55901。在仓库执行 `python3 OpenMU/tests/solo_tides_loopback_admission.py --count 500 --hold 6`。脚本只连接 IPv4 本机，不登录、不发送数据，也不会启、停任何服务；每个 socket 收到并校验真实 S6 `GameServerEntered` 12 字节欢迎包，临时保持，然后全部自行关闭。
3. 停掉本机独立演示进程。验证时不得把目标换成线上服务器。

2026-12-03 UTC：当前源码在 .NET 10.0.404 Release 的 Startup 构建 0 错误，在内存演示服实测 1、100、250、500 个欢迎包均成功。最后阶段新增 250 个约 1.05 秒，到达 500 后保持 6 秒，全数仍打开。服务之后完成正常退出。该结果不是 500 个活跃的真实玩家，还缺账号数据库负载、已进地图遍历、战斗、网络延迟和长时间压力。
