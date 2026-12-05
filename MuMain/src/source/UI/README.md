# 客户端界面导览

管理游戏窗口、HUD、物品展示和交互；不决定服务端战斗和交易结果。

新界面一般由 NewUISystem 注册；登录/创角有独立入口，先确认当前场景及窗口状态。

## 主要文件

- [NewUISystem.cpp](NewUI/NewUISystem.cpp)：窗口注册、可见性调度与交互仲裁。
- [NewUIOptionWindow.cpp](NewUI/Options/NewUIOptionWindow.cpp)：设置窗口及输入操作。
- [NewUIMainFrameWindow.cpp](NewUI/HUD/NewUIMainFrameWindow.cpp)：主 HUD 和常用快捷栏。
- [NewUINPCDialogue.cpp](NewUI/NPCs/NewUINPCDialogue.cpp)：NPC 会话显示和选择。
- [NewUINPCShop.cpp](NewUI/NPCs/NewUINPCShop.cpp)：商店展示与购买入口。
- [NewUIChronicleWindow.cpp](NewUI/Dialogs/NewUIChronicleWindow.cpp)：编年史面板与交互。
- [NewUIHelpWindow.cpp](NewUI/Dialogs/NewUIHelpWindow.cpp)：按键帮助。
- [LoginWin.cpp](Windows/LoginWin.cpp)：账号登录入口。
- [CharMakeWin.cpp](../Character/CharMakeWin.cpp)：创建角色。
- [ServerSelWin.cpp](Windows/ServerSelWin.cpp)：服务器选择。
- [RegisterWin.cpp](Windows/RegisterWin.cpp)：注册界面。
- [InterfaceConstants.h](InterfaceConstants.h)：共享界面常量。
- [UiConstants.h](UiConstants.h)：界面布局共用定义。

## 动手顺序

1. 查窗口何时创建和销毁，确认所属场景。
2. 查 Render 与鼠标命中是否共用有效矩形。
3. 查手柄焦点是否在隐藏、禁用项中新建。
4. 查下游是否已有服务端报价/合约检查。
5. 用同一语言、字号和物品样例复现边缘裁剪。

## 不能破坏的契约

- 输入与绘制共享坐标变换。
- 裁剪影响绘制和命中区，不只隐藏像素。
- 焦点对象销毁或隐藏后不能继续占焦点。
- 不能在 UI 自算金币最终扣款覆盖服务端价格。
- 文本长度按像素，而不是 Unicode 码元数。
- 多页和回退按键保持可达。
- 模态窗口保持当前输入所有权。
- 暂时的界面状态不能写回全局玩法。

## 如何验证

- 测试高 DPI、宽屏、至少一种长文本语言及缺字。
- 用键鼠与可替代的手柄输入逐项核对。
- 核对背包和 NPC 商店真正的输入跟踪。
- 无原素材时运行合成布局或 native 测试。
- 修改持久化设置时观察保存次数。

## 下一站

- [架构导航](../../../../ARCHITECTURE.md)：按数据流继续找调用方和下游。
- [贡献指南](../../../../CONTRIBUTING.md)：按平台选择真实构建命令。
- [防劣化手册](../../../../AGENTS.md)：判断哪些历史和生成区不要动。
- 尚不能复现的用户场景，请记录相同配置、复现步骤与平台，不猜为回归。
- 提交前记录受影响的入口、输入、输出、不变量及适用的测试。

## 接手检查

- 每个改动应能指出本页的哪个接口/边界需要变化。
- 若实际需要改变不变量，独立提交行为变更与迁移测试，勿当成纯可读性重构。
