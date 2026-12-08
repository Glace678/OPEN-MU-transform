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

## Modal geometry, helper pages and text measurement

- [MessageBoxLayoutSpec](NewUI/Dialogs/MessageBoxLayoutSpec.h) lays out a frame, text, input and action strip in the same reference coordinates as the renderer. Odd frame heights retain a half-unit center; buttons snap once before painting or integer hit-testing. Stacked custom actions can use the same centered alignment without turning their purpose-specific callbacks into a generic close.
- The top dialog publishes only visible, enabled [button rectangles](NewUI/Dialogs/MessageBoxButton.h). [ModalActionFocus](NewUI/Dialogs/ModalActionFocus.h) routes controller confirmation through the same pointer-release callback as a click. Cancel honors the dialog's own Escape/cancel binding or a visible cancel button. Popping or releasing a dialog clears its focus registry; the portable text editor does not retain a destroyed input.
- [MuHelperLayout](NewUI/MuHelperLayout.h) places tab radios and extension controls. The same class/tab predicate selects buttons, checkboxes, slot backgrounds and their focus nodes. A hidden potion slider or party control cannot be navigated from another page.
- [WrappedTextCache](Legacy/WrappedTextCache.h) is a per-thread O(1) hashed LRU with at most 384 entries and 524,288 text-plus-output code units. Source text, output shape and selected font metrics form the key so multi-font frames do not evict one another; font pack revision and resolution scale changes clear the generation. Oversized requests use the canonical wrapper directly.

Native regression targets are `ui_dialog_and_muhelper_layout_contract_tests`, `ui_text_wrap_cache_tests` and `ui_chat_glyph_painter_flush_tests`. The wrap-cache target measured 10,320 uncached extent calls versus 43 in a 240-frame repeated-label test. This is an extent-call count, not an FPS claim. To run the real Mesa skin/readback and focus teardown test, enable `ENABLE_FRAMEBUFFER_CAPTURE_TESTS`, build the native client and run `ctest -R ui_modal_legacy_mesa_framebuffer --output-on-failure`. The fixture generates disposable diagnostic textures; no original game assets are required.

### Source size at the pinned baseline

| Entry compilation unit | Baseline lines | Now |
| --- | ---: | ---: |
| [UIControls.cpp](Legacy/UIControls.cpp) | 7,359 | 1,101 |
| [UIWindows.cpp](Legacy/UIWindows.cpp) | 6,197 | 1,411 |
| [NewUICustomMessageBox.cpp](NewUI/Dialogs/NewUICustomMessageBox.cpp) | 8,216 | 808 |
| [NewUICommonMessageBox.cpp](NewUI/Dialogs/NewUICommonMessageBox.cpp) | 3,966 | 343 |
| [NewUIMuHelper.cpp](NewUI/NewUIMuHelper.cpp) | 3,514 | 434 |

The five original units total 29,252 lines at the pinned revision; the common-dialog file there is 3,966 lines. The table reports actual files, not an estimate of deleted functionality.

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
