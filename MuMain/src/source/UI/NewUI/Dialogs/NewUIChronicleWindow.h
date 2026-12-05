#pragma once

#include "ChronicleControls.h"
#include "Network/Server/ChronicleReader.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

class CUITextInputBox;
namespace SEASON3B
{
class CNewUIObj;
}

namespace UI::Chronicle
{
/// The director uses the normal UI input/IME and focus service, including in editor-free builds.
class Window
{
public:
    enum class Result
    {
        Outside,
        Handled,
        Back,
        Close
    };

    explicit Window(SEASON3B::CNewUIObj& owner);
    ~Window();
    void   Open(bool world);
    void   Leave();
    void   SetPosition(int right, int top);
    Result Mouse();
    Result Keys();
    void   Render();

private:
    enum class Tab
    {
        World,
        Journal,
        Company,
        Models
    };
    struct Widget
    {
        Action         action;
        const wchar_t* text;
        int            x, y, w = 98, h = 23;
        bool           selected = false;
    };

    std::vector<Widget>      Layout() const;
    void                     AppendWorldWidgets(std::vector<Widget>& widgets) const;
    void                     AppendJournalWidgets(std::vector<Widget>& widgets) const;
    void                     AppendCompanyWidgets(std::vector<Widget>& widgets) const;
    void                     AppendModelWidgets(std::vector<Widget>& widgets) const;
    Result                   HitWidgets();
    bool                     SelectTab(Action action);
    Network::Chronicle::Feed SelectedFeed() const;
    int                      VisibleRows() const;
    void                     DrawPage();
    void                     DrawWidget(const Widget& widget, bool keyboardFocus);
    Result                   Activate(Action action);
    void                     Sync();
    void                     Edit(const Widget&);
    void                     StopEditing();
    void                     Scroll(int amount);
    std::wstring&            Field(Action action);
    void                     DrawReader(int y, int rows);
    void                     DrawField(const Widget&);

    SEASON3B::CNewUIObj&                     owner_;
    std::unique_ptr<CUITextInputBox>         input_;
    Tab                                      tab_         = Tab::World;
    Network::Chronicle::Feed                 visibleFeed_ = Network::Chronicle::Feed::Journal;
    Choices                                  choices_;
    int                                      x_ = 18, y_ = 8, offset_ = 0;
    std::optional<Action>                    edit_, drag_;
    std::array<std::vector<std::wstring>, 3> heading_;
    std::vector<std::wstring>                lines_;
    std::uint64_t                            revision_           = ~std::uint64_t{}, epoch_{};
    const wchar_t*                           hint_               = nullptr;
    bool                                     modelsOptInPending_ = false;
};
}
