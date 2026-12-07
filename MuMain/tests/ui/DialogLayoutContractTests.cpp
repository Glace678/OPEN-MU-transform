// Drive the real modal manager and real button renderer with recorded host input.
#include "stdafx.h"
#include <doctest.h>
#include "UI/NewUI/Dialogs/MessageBoxButton.h"
#include "UI/NewUI/MuHelperLayout.h"
#include "UI/NewUI/NewUIManager.h"
#include "UI/Legacy/UIControls.h"
#include "Core/Input/GamepadService.h"
#include "Render/Textures/ZzzOpenglUtil.h"
#include <array>
#include <iostream>
#include <map>

HWND g_hWnd{};
int MouseX{}, MouseY{};
bool MouseLButton{}, MouseLButtonPush{}, MouseLButtonPop{};
bool MouseRButton{}, MouseRButtonPush{}, MouseRButtonPop{};

namespace
{
using namespace SEASON3B;
using namespace UI::Dialogs;
using Core::Input::FocusDirection;
using Core::Input::FocusNavigator;
std::vector<DialogRect> painted;
struct Modal : CNewUIMessageBoxBase
{
    MessageBoxLayoutSpec spec;
    std::array<CNewUIMessageBoxButton, 3> buttons;
    int confirm = -1, cancel{};
    bool usePointerCancel{};

    void Configure(ButtonPreset preset)
    {
        CreateCentered(230, preset == ButtonPreset::YesNo ? 147 : 146);
        spec = MessageBoxLayoutSpec::Place(FrameRect(), preset, 140, 22);
        for (unsigned i = 0; i < spec.count; ++i)
        {
            const auto r = spec.actions[i];
            buttons[i].SetInfo(1, r.x, r.y, r.width, r.height, CNewUIMessageBoxButton::MSGBOX_BTN_SIZE_OK);
        }
        AddCallbackFunc(Click, MSGBOX_EVENT_MOUSE_LBUTTON_UP);
        usePointerCancel = preset == ButtonPreset::Three;
        if (usePointerCancel)
            buttons[spec.count - 1].SetCancelAction();
        else
            AddCallbackFunc(Cancel, MSGBOX_EVENT_USER_COMMON_CANCEL);
    }
    static CALLBACK_RESULT Click(CNewUIMessageBoxBase* base, const leaf::xstreambuf&)
    {
        auto& self = *static_cast<Modal*>(base);
        for (unsigned i = 0; i < self.spec.count; ++i)
            if (self.buttons[i].IsMouseIn())
                self.confirm = int(i);
        return CALLBACK_CONTINUE;
    }
    static CALLBACK_RESULT Cancel(CNewUIMessageBoxBase* base, const leaf::xstreambuf&)
    {
        ++static_cast<Modal*>(base)->cancel;
        return CALLBACK_CONTINUE;
    }
    bool Update() override { return true; }
    bool Render() override
    {
        for (unsigned i = 0; i < spec.count; ++i)
            buttons[i].Render();
        return true;
    }
};

struct Scene
{
    CNewUIManager ui;
    CNewUIMessageBoxMng& manager = *g_MessageBox;
    Modal* modal{};
    Scene(ButtonPreset preset)
    {
        painted.clear();
        observeDialogPaint = [](float x, float y, float w, float h) { painted.push_back({x,y,w,h}); };
        REQUIRE(manager.Create(&ui));
        modal = manager.NewMessageBox(MSGBOX_CLASS(Modal));
        REQUIRE(modal);
        modal->Configure(preset);
        REQUIRE(manager.Render());
    }
    ~Scene()
    {
        manager.Release();
        observeDialogPaint = nullptr;
    }
    void Confirm()
    {
        auto& edge = Core::Input::GamepadService::Instance().state.pointer;
        edge.leftPressed = true;
        MouseLButtonPush = true;
        manager.UpdateMouseEvent();
        manager.Update();
        edge = {false, true};
        MouseLButtonPush = false;
        MouseLButtonPop = true;
        manager.UpdateMouseEvent();
        manager.Update();
        edge = {};
        MouseLButtonPop = false;
    }
};

void VerifyContact(Modal& modal, unsigned i, float sx, float sy)
{
    auto& b = modal.buttons[i];
    const auto r = painted.at(i);
    const auto node = FocusNavigator::Instance().Current();
    REQUIRE(node);
    CHECK(node->x * sx == r.x * sx);
    CHECK(node->y * sy == r.y * sy);
    CHECK(node->width * sx == r.width * sx);
    CHECK(node->height * sy == r.height * sy);
    MouseX = int(r.x);
    MouseY = int(r.y);
    CHECK(b.IsMouseIn());
    MouseX = int(r.x + r.width - 1);
    MouseY = int(r.y + r.height - 1);
    CHECK(b.IsMouseIn());
    ++MouseX;
    CHECK_FALSE(b.IsMouseIn());
    --MouseX;
    ++MouseY;
    CHECK_FALSE(b.IsMouseIn());
}

void VerifyScene(ButtonPreset preset, int w, int h)
{
    MouseX = MouseY = 0;
    Scene scene(preset);
    auto& modal = *scene.modal;
    const auto frame = modal.FrameRect();
    const float sx = float(w) / REFERENCE_WIDTH, sy = float(h) / REFERENCE_HEIGHT;
    CHECK((frame.x + frame.width / 2) * sx == w / 2);
    CHECK((frame.y + frame.height / 2) * sy == h / 2);
    auto& nav = FocusNavigator::Instance();
    REQUIRE(nav.Size() == modal.spec.count);
    REQUIRE(painted.size() == modal.spec.count);
    REQUIRE(nav.SetCurrent(&modal, 1));
    for (unsigned i = 0; i < modal.spec.count; ++i)
    {
        if (i)
            REQUIRE(nav.Move(FocusDirection::Right));
        VerifyContact(modal, i, sx, sy);
        scene.Confirm();
        CHECK(modal.confirm == int(i));
    }
    if (modal.spec.count > 1)
        CHECK(nav.Move(FocusDirection::Left));
    modal.confirm = -1;
    pressedKey = VK_ESCAPE;
    scene.manager.UpdateKeyEvent();
    scene.manager.Update();
    pressedKey = 0;
    if (modal.usePointerCancel)
        CHECK(modal.confirm == int(modal.spec.count - 1));
    else
        CHECK(modal.cancel == 1);
    scene.manager.PopMessageBox();
    CHECK(nav.Size() == 0);
}
}

TEST_CASE("every modal preset keeps actual paint, pointhits and focus equal at each drawable size")
{
    constexpr std::array<POINT,4> sizes{{{800,600},{1920,1080},{2560,1440},{3440,1440}}};
    for (const auto size : sizes)
    {
        for (const auto type : {ButtonPreset::Ok, ButtonPreset::OkCancel, ButtonPreset::YesNo,
                                ButtonPreset::Three, ButtonPreset::TextInput})
            VerifyScene(type, size.x, size.y);
        std::cout << size.x << "x" << size.y << ": draw/pointer/focus and controller actions checked\n";
    }
}

namespace
{
namespace H = UI::HelperLayout;
// Record the native widget binding the same adapters feed to the real checkbox and button.
struct WidgetBounds
{
    H::Rect r{};
    void CheckBoxInfo(int x, int y, int w, int h) { r = {x, y, w, h}; }
    void ChangeButtonInfo(int x, int y, int w, int h) { r = {x, y, w, h}; }
};

void CheckEdges(H::Rect r)
{
    MouseX = r.x;
    MouseY = r.y;
    CHECK(CheckMouseIn(r.x, r.y, r.width, r.height));
    MouseX += r.width - 1;
    MouseY += r.height - 1;
    CHECK(CheckMouseIn(r.x, r.y, r.width, r.height));
    ++MouseX;
    CHECK_FALSE(CheckMouseIn(r.x, r.y, r.width, r.height));
    --MouseX;
    ++MouseY;
    CHECK_FALSE(CheckMouseIn(r.x, r.y, r.width, r.height));
}
void CheckPublished(const void* owner, unsigned id, H::Rect r, float sx, float sy)
{
    auto& nav = FocusNavigator::Instance();
    REQUIRE(nav.SetCurrent(owner, id));
    const auto node = nav.Current();
    REQUIRE(node);
    WidgetBounds box, button;
    H::PlaceButton(button, r);
    H::PlaceCheck(box, r);
    for (const auto draw : {box.r, button.r})
    {
        CHECK(node->x * sx == draw.x * sx);
        CHECK(node->y * sy == draw.y * sy);
        CHECK(node->width * sx == draw.width * sx);
        CHECK(node->height * sy == draw.height * sy);
        CheckEdges(draw);
    }
}

void CheckHelperPages(int w, int h)
{
    const float sx = float(w) / REFERENCE_WIDTH, sy = float(h) / REFERENCE_HEIGHT;
    constexpr int x = 110, y = 8;
    auto& nav = FocusNavigator::Instance();
    for (int page = H::Skill2; page <= H::ElfParty; ++page)
    {
        const auto layout = H::Extension::Place(page, x, y);
        nav.BeginFrame();
        for (unsigned i = 0; i < layout.count; ++i)
            REQUIRE(H::Publish(nav, &layout, layout.controls[i].id, layout.controls[i].bounds));
        nav.EndFrame();
        REQUIRE(nav.Size() == layout.count);
        for (unsigned i = 0; i < layout.count; ++i)
            CheckPublished(&layout, layout.controls[i].id, layout.controls[i].bounds, sx, sy);
    }
    const auto close = H::Close(x, y);
    nav.BeginFrame();
    REQUIRE(H::Publish(nav, &close, 100, close));
    for (int i = 0; i < 3; ++i)
        REQUIRE(H::Publish(nav, &close, i, H::Tab(i, x, y)));
    nav.EndFrame();
    CheckPublished(&close, 100, close, sx, sy);
    for (int i = 0; i < 3; ++i)
    {
        const auto r = H::Tab(i, x, y);
        CHECK(r.x == x + 10 + i * 57);
        CHECK(r.width == 56);
        CheckPublished(&close, i, r, sx, sy);
    }
    nav.Clear();
}
}
TEST_CASE("all helper tab and extension controls expose only their painted page rectangles")
{
    for (auto [w,h] : std::array<POINT,4>{{{800,600},{1920,1080},{2560,1440},{3440,1440}}})
        CheckHelperPages(w, h);
}

TEST_CASE("helper control selection rejects hidden tabs and invalid professions identically for all adapters")
{
    struct Toggle { int iNumTab{}; bool class_character[2]{}; };
    std::map<int, Toggle> entries{{3,{0,{true,false}}},{4,{-1,{false,true}}},{5,{1,{true,true}}}};
    const auto select = [&](int tab, int job) {
        return H::VisitVisible(entries, tab, job, [](int, const auto&) { return true; });
    };
    CHECK(select(0,0) == 3);
    CHECK(select(1,0) == 5);
    CHECK(select(0,1) == 4);
    CHECK(select(2,0) == -1);
    CHECK(select(1,2) == -1);
    CHECK(select(1,-1) == -1);
}

TEST_CASE("connected controller outline follows the visible focused action without expanding its edges")
{
    Scene scene(ButtonPreset::Three);
    static std::vector<DialogRect> outline;
    auto& pad = Core::Input::GamepadService::Instance();
    pad.connected = true;
    observeDialogOverlay = [](float x, float y, float w, float h) { outline.push_back({x,y,w,h}); };
    auto& nav = FocusNavigator::Instance();
    for (unsigned i = 0; i < scene.modal->spec.count; ++i)
    {
        outline.clear();
        REQUIRE(nav.SetCurrent(scene.modal, i + 1));
        REQUIRE(scene.manager.Render());
        const auto r = scene.modal->spec.actions[i];
        REQUIRE(outline.size() == 4);
        CHECK(outline[0].x == r.x);
        CHECK(outline[0].width == r.width);
        CHECK(outline[1].y + outline[1].height == r.y + r.height);
        CHECK(outline[2].y == r.y);
        CHECK(outline[2].height == r.height);
        CHECK(outline[3].x + outline[3].width == r.x + r.width);
    }
    observeDialogOverlay = nullptr;
    pad.connected = false;
}

TEST_CASE("controller confirmation captured by the keyboard does not leak to its underlying dialog")
{
    Scene scene(ButtonPreset::OkCancel);
    auto& edge = Core::Input::GamepadService::Instance().state.pointer;
    edge = {true, false};
    scene.manager.UpdateMouseEvent();
    scene.manager.Update();
    edge = {false, true};
    scene.manager.UpdateMouseEvent();
    scene.manager.Update();
    edge = {};
    CHECK(scene.modal->confirm == -1);
    scene.Confirm();
    CHECK(scene.modal->confirm >= 0);
}
