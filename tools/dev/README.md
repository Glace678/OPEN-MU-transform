# 本地开发命令

发布与持续集成不经由本目录的个人开发脚本。标准入口在[贡献指南](../../CONTRIBUTING.md)。

- [configure_main.bat](configure_main.bat)：配置旧的 Windows x86 开发树。
- [build_main.bat](build_main.bat)：编译同一开发树的 `Main`。
- [diag_build.bat](diag_build.bat)：尝试从已配置的开发树导出诊断。
- [dumpenv.ps1](dumpenv.ps1)：检查自己的 Windows 调试进程中的环境变量。输出可能含凭据，勿上传或发布。
- [packtool.py](packtool.py)：检查/整理本地打包内容；先看 `--help`。

从任意当前工作目录调用时，三条批处理都通过脚本位置找到同一个仓库。
日常 x64 构建优先用 MuMain 构建预设；x86 脚本保留用于旧开发环境。
