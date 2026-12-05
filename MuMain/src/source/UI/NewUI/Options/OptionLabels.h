// 设置面板显示的选项标题，独立于焦点、布局、存储与输入绑定。
// Caption 的参数是 OptionsLayout 定义的 Control，返回当前语言的借用文本。
// 标签在每次查询时读取，不跨语言切换缓存 I18N 指针。
// 无法识别的枚举沿用空字符串，不偷偷选用另外一项设置。
// 移动与桌面用同一组字段，控件是否可见由调用方决定。
#pragma once

namespace UI::Options
{
enum class Control : int;
const wchar_t* Caption(Control id);
}
