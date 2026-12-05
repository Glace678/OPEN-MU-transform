# 本地部署与维护

不要把部署脚本当成测试：它们可能写入本地安装目录或重启正在运行的服务。
本地安装根通过 `MU_SERVER_ROOT` 配置。各命令与开发仓库位置无关，
部署脚本会从自己的位置找到仓库构建输出及 manifest 签名工具。

- [deploy_server_update.py](deploy_server_update.py)：更新本地服务端程序集并验证启动。
- [patch_manifest.py](patch_manifest.py)：重新计算 manifest 校验字段；已签名 manifest 不会自动降为未签名。
- [provision_secrets.ps1](provision_secrets.ps1)、[provision_account.ps1](provision_account.ps1)：仅用于本地 Windows 安装的密钥和账号初始化。
- [local-credentials.ps1](local-credentials.ps1)：两条 Windows 启动/配置脚本复用的本地凭据接口。
- [start_client.ps1](start_client.ps1)：启动本地客户端并管理临时凭据文件。
- [make_shortcut.ps1](make_shortcut.ps1)：给已安装的本地客户端创建桌面入口。
- [wakeup_claude.py](wakeup_claude.py)：个人旧自动化归档，不是项目部署、构建或测试的前置条件。

签名密钥、生成的 SQL 和临时凭据目录不进 Git；使用测试夹具而不是生产安装验证脚本。
