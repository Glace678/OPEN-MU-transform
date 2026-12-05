# 可读性门禁与差分验证

从仓库根目录执行。静态门禁只用 Python 3 标准库，不要求编译器或网络：

```sh
python3 -m unittest discover -s tools/code-health/tests -v
python3 tools/code-health/check_readability.py --strict --limit 10000
```

门禁统计手写客户端、服务端和工具源码。新文件和列明的重点文件另查 120 列、嵌套三元、函数长度和控制深度。
既有大文件和 140 列超宽行按[固定基线](ratchet_baseline.json)逐文件比较；不要为消除告警而改写基线。
Python 用 AST；C++ 和 C# 用轻量词法分析，不会展开每种条件编译组合，也不能代替编译、测试或人工审查。

Markdown 相对引用默认检查本仓库跟踪的一方文档（传入 `--include-vendor-docs` 可一并扫描第三方目录）。报告只列问题，不改文件。
`--limit` 只限制打印的条数，不改变退出码。
如需独立核验基线，在单独的干净 checkout 检出 `8f59bc5c`，将当前版本的检查脚本指向该 checkout 并运行 `--snapshot`；
输出应与固定基线文件逐字节相同。不要在有工作进度的分支上切换版本或重置工作树。

## 用生产源码复核物品规则

[差分驱动](evidence/compare_inventory.py)把基线与当前分支的实际 C++ 函数编译进[同一个测试程序](evidence/InventoryRuleOracle.cpp)。
先依照[中文构建指南](../../README.zh-CN.md)配置 Linux 版 MuMain，将 `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON` 加入配置命令，
再用同一套编译环境和实际构建目录运行：

```sh
python3 tools/code-health/evidence/compare_inventory.py "$BUILD_DIR/compile_commands.json"
```

它比较 200,000 对物品排序结果、所有物品的 16 级 × 17 栏帮助数值、655,360 个入场券输入和 4,096 个徽标色值。
物品帮助表预填非零哨兵，确保不应写的栏位也保持不变。所有随机输入使用固定种子。
这些是合成内存状态，不覆盖真实角色、商业素材、线上交易或实际帧率。
