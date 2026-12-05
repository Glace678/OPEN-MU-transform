#include "stdafx.h"
#include "NewUIChronicleWindow.h"

#include "ChronicleActions.h"
#include "Core/Input/FocusNavigator.h"
#include "Core/Platform/GameTextDC.h"
#include "Core/Text/TextLineWrap.h"
#include "Data/Translation/MultiLanguage.h"
#include "I18N/All.h"
#include "UI/Legacy/UIControls.h"
#include "UI/NewUI/NewUIBase.h"
#include "UI/NewUI/NewUICommon.h"

#include <algorithm>

namespace UI::Chronicle
{
namespace
{
constexpr int Width = 332, Height = 444, Row = 13, SliderX = 123, SliderW = 163;
using enum Action;
namespace C = I18N::Chronicle;
using SEASON3B::CheckMouseIn;
using SEASON3B::IsPress;
using SEASON3B::IsRelease;
using SEASON3B::IsRepeat;

bool IsField(Action a) { return a == ThemeField || a == GenreField || a == DialogueField; }

void Fill(int x,int y,int w,int h,unsigned char red,unsigned char green,unsigned char blue,unsigned char alpha=255)
{
    glColor4ub(red,green,blue,alpha);
    RenderColor(float(x),float(y),float(w),float(h));
    EndRenderColor();
    glColor4ub(255,255,255,255);
}

void Label(int x,int y,int w,const wchar_t* text,bool center=false,bool gold=false)
{
    if (!text || !*text) return;
    g_pRenderText->SetTextColor(gold ? 253 : 226,gold ? 211 : 226,gold ? 136 : 215,255);
    g_pRenderText->SetBgColor(0);
    g_pRenderText->RenderText(x,y,text,w,0,center ? RT3_SORT_CENTER : RT3_SORT_LEFT);
}

int Measure(const wchar_t* text,std::size_t length)
{
    SIZE size{};
    MuGameTextExtent(g_pRenderText->GetFontDC(),text,static_cast<int>(length),&size);
    return g_fScreenRate_x>0.f ? static_cast<int>(size.cx/g_fScreenRate_x) : size.cx;
}

std::wstring Wide(const std::string& text)
{
    std::vector<wchar_t> out(text.size()+1,L'\0');
    CMultiLanguage::ConvertFromUtf8Buffer(out.data(),out.size(),text.data(),static_cast<int>(text.size()));
    return out.data();
}

std::vector<std::wstring> Wrapped(std::wstring_view text,int width)
{
    std::vector<std::wstring> out;
    while (!text.empty())
    {
        const auto end=text.find(L'\n');
        const auto fragment=text.substr(0,end);
        if (fragment.empty()) out.emplace_back();
        else
        {
            auto lines=WrapTextToWidth(std::wstring(fragment),width,Measure);
            out.insert(out.end(),lines.begin(),lines.end());
        }
        if (end==std::wstring_view::npos) break;
        text.remove_prefix(end+1);
    }

    return out;
}
}

Window::Window(SEASON3B::CNewUIObj& owner) : owner_(owner), input_(std::make_unique<CUITextInputBox>())
{
    input_->Init(g_hWnd,210,18,180);
    input_->SetBackColor(0,0,0,0);
    input_->SetTextColor(255,245,235,208);
    input_->SetFont(g_hFont);
    input_->SetState(UISTATE_HIDE);
}

Window::~Window() { Leave(); }
void Window::Open(bool world)
{
    Leave(); Sync(); tab_ = world ? Tab::World : Tab::Journal;
}
void Window::Leave()
{
    StopEditing(); drag_.reset(); modelsOptInPending_=false; offset_=0; hint_=nullptr;
}
void Window::SetPosition(int right,int top)
{
    x_=(std::max)(10,right-Width-4);
    y_=(std::clamp)(top,4,28);
}

std::vector<Window::Widget> Window::Layout() const
{
    // Use universal escapes for UI glyphs: MSVC may use a legacy source code page.
    std::vector<Widget> out =
    {
        {World,C::WorldTab,12,34,74,23,tab_==Tab::World},{Journal,C::JournalTab,90,34,74,23,tab_==Tab::Journal},
        {Company,C::CompanionTab,168,34,74,23,tab_==Tab::Company},{Models,C::ModelsTab,246,34,74,23,tab_==Tab::Models},
        {Back,C::BackLabel,12,7,62,20},{Close,L"\u00D7",296,7,24,20},
    };
    auto add=[&](Action a,const wchar_t* label,int x,int y,int w=98,int h=23,bool active=false)
    { out.push_back({a,label,x,y,w,h,active}); };
    switch(tab_)
    {
        case Tab::World:
            add(Family,C::Family,12,78,100,23,choices_.scope==0); add(Party,C::Party,116,78,100,23,choices_.scope==1);
            add(Realm,C::Realm,220,78,100,23,choices_.scope==2);
            add(PreviousSlot,L"\u2039",12,107,29); add(NextSlot,L"\u203A",79,107,29);
            add(NewWorld,C::NewWorld,116,107,100); add(OpenWorld,C::OpenWorld,220,107,100);
            add(ThemeField,C::ThemeHint,12,152,212); add(Reshape,C::Reshape,230,152,90);
            add(GenreField,C::GenreHint,12,201,212); add(ApplyGenre,C::ApplyGenre,230,201,90);
            add(ActionPreset,C::ActionPreset,12,231,74); add(DiscoveryPreset,C::DiscoveryPreset,90,231,74);
            add(MysteryPreset,C::MysteryPreset,168,231,74); add(SurvivalPreset,C::SurvivalPreset,246,231,74);
            add(ActionWeight,C::ActionWeight,12,264,308,25); add(DiscoveryWeight,C::DiscoveryWeight,12,291,308,25);
            add(MysteryWeight,C::MysteryWeight,12,318,308,25); add(SurvivalWeight,C::SurvivalWeight,12,345,308,25);
            add(Classic,C::Classic,12,407,308,25);
            break;
        case Tab::Journal:
            add(Up,L"\u25B2",262,139,27,20); add(Down,L"\u25BC",293,139,27,20);
            add(Witness,C::Witness,12,280,86,22,!choices_.companion);
            add(Companion,C::Companion,102,280,86,22,choices_.companion);
            add(Status,C::Status,210,280,110,22);
            add(DialogueField,C::DialogueHint,12,307,234); add(Speak,C::Speak,252,307,68);
            add(Scene,C::Scene,12,336,100); add(Memories,C::Memories,116,336,100); add(Ties,C::Ties,220,336,100);
            add(Commission,C::Commission,12,360,100); add(Accept,C::Accept,116,360,100); add(Chapter,C::Chapter,220,360,100);
            add(Inspect,C::Inspect,12,384,100); add(Listen,C::Listen,116,384,100); add(Record,C::Record,220,384,100);
            add(Pledge,C::Pledge,12,408,100); add(Keep,C::Keep,116,408,100); add(Break,C::Break,220,408,100);
            break;
        case Tab::Company:
            add(Escort,C::Escort,12,94,150,29); add(Hold,C::Hold,170,94,150,29);
            add(AudienceOn,C::AudienceOn,12,162,150,29); add(AudienceOff,C::AudienceOff,170,162,150,29);
            add(PerformParty,C::PerformParty,12,201,150,29); add(PerformNearby,C::PerformNearby,170,201,150,29);
            add(Up,L"\u25B2",262,252,27,20); add(Down,L"\u25BC",293,252,27,20);
            break;
        case Tab::Models:
            add(Online,modelsOptInPending_ ? C::ConfirmOnline : C::Online,12,78,150,29);
            add(Offline,C::Offline,170,78,150,29);
            add(RefreshRoutes,C::RefreshRoutes,12,118,150,26); add(ReloadRoutes,C::ReloadRoutes,170,118,150,26);
            add(Up,L"\u25B2",262,191,27,20); add(Down,L"\u25BC",293,191,27,20);
            break;
    }

    return out;
}

Window::Result Window::Activate(Action a)
{
    StopEditing();
    if (a==Back) return Result::Back;
    if (a==Close) return Result::Close;
    if (a==World || a==Journal || a==Company || a==Models)
    {
        tab_=a==World ? Tab::World : a==Journal ? Tab::Journal : a==Company ? Tab::Company : Tab::Models;
        modelsOptInPending_=false; hint_=nullptr; offset_=0;
        if (!Network::Chronicle::Journal().Pending())
        {
            if (a==Models) Send(Command(RefreshRoutes,choices_));
            if (a==Journal && Network::Chronicle::Journal().Panel()[0].empty()) Send(Command(Status,choices_));
        }

        return Result::Handled;
    }

    if (a==Family || a==Party || a==Realm) choices_.scope = a==Family ? 0u : a==Party ? 1u : 2u;
    else if (a==PreviousSlot && choices_.slot>0) --choices_.slot;
    else if (a==NextSlot && choices_.slot<7) ++choices_.slot;
    else if (a>=ActionPreset && a<=SurvivalPreset) SetPreset(choices_,a);
    else if (a==Up || a==Down) Scroll(a==Up ? -5 : 5);
    else if (a==Witness || a==Companion) choices_.companion=a==Companion;
    else if (a==Online && !modelsOptInPending_) { modelsOptInPending_=true; return Result::Handled; }
    else
    {
        auto message=Command(a,choices_);
        if (message.empty())
        {
            if (a==Reshape || a==Speak) hint_=C::NeedText;
            return Result::Handled;
        }
        if (Send(message))
        {
            if (a==Speak) choices_.dialogue.clear();
            offset_=0; hint_=nullptr;
            if (a==OpenWorld || a==NewWorld || a==Reshape) tab_=Tab::Journal;
        }
        else hint_=C::SendFailed;
        modelsOptInPending_=false;
    }

    return Result::Handled;
}

void Window::Sync()
{
    const auto& r=Network::Chronicle::Journal();
    if (r.Epoch()!=epoch_)
    {
        epoch_=r.Epoch(); StopEditing(); drag_.reset(); choices_={}; hint_=nullptr; modelsOptInPending_=false; offset_=0;
    }

    using Network::Chronicle::Feed;
    const auto feed=tab_==Tab::Models ? Feed::Models : tab_==Tab::Company ? Feed::Company : Feed::Journal;
    if (r.Revision()==revision_ && visibleFeed_==feed) return;
    revision_=r.Revision(); visibleFeed_=feed;
    g_pRenderText->SetFont(g_hFont);
    for (std::size_t i=0;i<heading_.size();++i) heading_[i]=Wrapped(Wide(r.Panel()[i]),304);
    auto body=r.Text(feed);
    if (feed==Feed::Journal && !r.Cue().empty())
    {
        if (!body.empty()) body+="\n\n";
        body+=r.Cue();
    }
    lines_=Wrapped(Wide(body),296);
    Scroll(0);
}

std::wstring& Window::Field(Action a)
{
    if (a==ThemeField) return choices_.premise;
    if (a==GenreField) return choices_.genre;
    return choices_.dialogue;
}

void Window::Edit(const Widget& w)
{
    StopEditing(); edit_=w.action; hint_=nullptr;
    input_->SetPosition(x_+w.x+5,y_+w.y+3);
    input_->SetSize(w.w-10,w.h-5);
    input_->SetTextLimit(w.action==GenreField ? 58 : 180);
    input_->SetText(Field(w.action).c_str());
    input_->SetState(UISTATE_NORMAL);
    input_->GiveFocus();
    owner_.SetRelatedWnd(input_->GetHandle());
}

void Window::StopEditing()
{
    if (!edit_) return;
    std::array<wchar_t,256> buf{};
    input_->GetText(buf.data(),static_cast<int>(buf.size()));
    Field(*edit_)=buf.data(); edit_.reset();
    input_->SetState(UISTATE_HIDE);
    owner_.SetRelatedWnd(nullptr);
}

void Window::Scroll(int amount)
{
    const int visible=tab_==Tab::Journal ? 8 : tab_==Tab::Company ? 11 : 15;
    offset_=(std::clamp)(offset_+amount,0,(std::max)(0,static_cast<int>(lines_.size())-visible));
}

Window::Result Window::Keys()
{
    if (IsPress(VK_ESCAPE))
    {
        if (edit_) { StopEditing(); return Result::Handled; }
        return Result::Back;
    }

    if (edit_ && IsPress(VK_RETURN))
    {
        if (*edit_==DialogueField) return Activate(Speak);
        StopEditing(); return Result::Handled;
    }
    if (edit_) return Result::Outside;

    const auto focused=Core::Input::FocusNavigator::Instance().Current();
    if (focused && focused->owner==reinterpret_cast<std::uintptr_t>(this))
    {
        auto a=static_cast<Action>(focused->id);
        if (IsSlider(a) && (IsPress(VK_LEFT) || IsRepeat(VK_LEFT) || IsPress(VK_RIGHT) || IsRepeat(VK_RIGHT)))
        {
            SetWeight(choices_,a,choices_.weights[focused->id-static_cast<unsigned>(ActionWeight)] +
                ((IsPress(VK_LEFT)||IsRepeat(VK_LEFT)) ? -5 : 5));
            return Result::Handled;
        }
    }

    if (IsPress(VK_PRIOR) || IsPress(VK_NEXT)) { Scroll(IsPress(VK_PRIOR) ? -5 : 5); return Result::Handled; }
    return Result::Outside;
}

Window::Result Window::Mouse()
{
    Sync();
    if (tab_==Tab::World)
    {
        for (auto a : {ActionWeight,DiscoveryWeight,MysteryWeight,SurvivalWeight})
        {
            const auto delta=Core::Input::FocusNavigator::Instance().TakeHorizontalAdjustment(this,static_cast<unsigned>(a));
            const auto idx=static_cast<unsigned>(a)-static_cast<unsigned>(ActionWeight);
            if (delta) SetWeight(choices_,a,choices_.weights[idx]+5*delta);
        }
    }

    if (drag_)
    {
        SetWeight(choices_,*drag_,ScaleWeight(MouseX,x_+SliderX,SliderW));
        if (!MouseLButton || IsRelease(VK_LBUTTON)) drag_.reset();
        return Result::Handled;
    }
    if (!CheckMouseIn(x_,y_,Width,Height)) return Result::Outside;
    if (MouseWheel != 0 && tab_!=Tab::World) { Scroll(-MouseWheel); MouseWheel=0; }
    if (IsPress(VK_LBUTTON) || IsRelease(VK_LBUTTON))
    {
        for (const auto& w : Layout())
        {
            if (!CheckMouseIn(x_+w.x,y_+w.y,w.w,w.h)) continue;
            if (IsSlider(w.action))
            {
                if (IsPress(VK_LBUTTON) && MouseX>=x_+SliderX-5 && MouseX<=x_+SliderX+SliderW+5)
                {
                    drag_=w.action;
                    SetWeight(choices_,w.action,ScaleWeight(MouseX,x_+SliderX,SliderW));
                }
                break;
            }

            if (!IsRelease(VK_LBUTTON)) break;
            if (IsField(w.action)) { if (edit_!=w.action) Edit(w); return Result::Handled; }
            return Activate(w.action);
        }
    }
    return Result::Handled;
}

void Window::DrawReader(int y,int rows)
{
    Fill(x_+11,y_+y-1,310,rows*Row+10,98,79,48,235);
    Fill(x_+12,y_+y,308,rows*Row+8,12,14,18,236);
    if (lines_.empty())
    {
        const auto pending=Network::Chronicle::Journal().Pending(visibleFeed_);
        if (!pending && tab_!=Tab::Journal) return;
        auto wrapped=Wrapped(pending ? C::Waiting : C::Hint,294);
        for (int i=0;i<rows && i<static_cast<int>(wrapped.size());++i)
            Label(x_+18,y_+y+5+i*Row,294,wrapped[static_cast<std::size_t>(i)].c_str());
        return;
    }

    for (int i=0;i<rows && offset_+i<static_cast<int>(lines_.size());++i)
        Label(x_+18,y_+y+5+i*Row,294,lines_[static_cast<std::size_t>(offset_+i)].c_str());
}

void Window::DrawField(const Widget& w)
{
    if (edit_==w.action) { input_->Render(); return; }
    const auto& field=Field(w.action);
    const auto parts=Wrapped(field.empty() ? std::wstring_view(w.text) : std::wstring_view(field),w.w-12);
    if (!parts.empty()) Label(x_+w.x+6,y_+w.y+6,w.w-12,parts.front().c_str());
}

void Window::Render()
{
    Sync();
    EnableAlphaTest();
    Fill(x_-2,y_-2,Width+4,Height+4,214,180,117);
    Fill(x_-1,y_-1,Width+2,Height+2,18,20,25);
    Fill(x_,y_,Width,Height,118,95,58);
    Fill(x_+1,y_+1,Width-2,Height-2,23,25,30,250);
    Fill(x_+2,y_+2,Width-4,28,45,35,31);
    Fill(x_+2,y_+30,Width-4,1,148,118,68);
    Fill(x_+8,y_+60,Width-16,1,82,68,45);
    g_pRenderText->SetFont(g_hFontBold);
    Label(x_+74,y_+11,204,C::Title,true,true);
    g_pRenderText->SetFont(g_hFont);
    if (tab_==Tab::World)
    {
        Label(x_+12,y_+64,308,C::Scope,false,true);
        Label(x_+43,y_+113,34,std::to_wstring(choices_.slot).c_str(),true,true);
        Label(x_+12,y_+138,308,C::Theme,false,true);
        Label(x_+12,y_+187,308,C::Genre,false,true);
        if (hint_) Label(x_+12,y_+381,308,hint_,false,true);
    }
    else if (tab_==Tab::Journal)
    {
        for (std::size_t lane=0;lane<heading_.size();++lane)
        {
            const int cap=lane==0 ? 1 : 2;
            for (int row=0;row<cap && row<static_cast<int>(heading_[lane].size());++row)
                Label(x_+12,y_+64+static_cast<int>(lane)*23+row*Row,308,heading_[lane][static_cast<std::size_t>(row)].c_str(),false,lane==0);
        }
        if (hint_) Label(x_+12,y_+144,245,hint_,false,true);
        else Label(x_+12,y_+144,245,C::Read,false,true);
        DrawReader(165,8);
    }
    else if (tab_==Tab::Company)
    {
        Label(x_+12,y_+72,308,C::Companion,false,true);
        Label(x_+12,y_+140,308,C::PublicStage,false,true);
        DrawReader(278,11);
    }
    else
    {
        Label(x_+12,y_+62,308,C::Mode,false,true);
        const auto lines=Wrapped(modelsOptInPending_ ? C::OnlineConsent : C::OperationsHint,304);
        for (int i=0;i<3 && i<static_cast<int>(lines.size());++i) Label(x_+12,y_+151+i*Row,308,lines[static_cast<std::size_t>(i)].c_str());
        Label(x_+12,y_+195,240,C::Metrics,false,true);
        DrawReader(217,15);
    }

    auto& nav=Core::Input::FocusNavigator::Instance();
    const auto focused=nav.Current();
    for (const auto& w : Layout())
    {
        const auto id=static_cast<unsigned>(w.action);
        const bool slider=IsSlider(w.action);
        nav.Register(this,id,float(x_+w.x),float(y_+w.y),float(w.w),float(w.h),true,slider);
        const bool active=(focused && focused->owner==reinterpret_cast<std::uintptr_t>(this) && focused->id==id) ||
            CheckMouseIn(x_+w.x,y_+w.y,w.w,w.h);
        const int x=x_+w.x, y=y_+w.y;
        Fill(x,y,w.w,w.h,active || w.selected ? 214 : 96,active || w.selected ? 180 : 79,active || w.selected ? 117 : 52);
        Fill(x+1,y+1,w.w-2,w.h-2,w.selected ? 68 : active ? 52 : slider ? 34 : 40,w.selected ? 56 : active ? 46 : 39,w.selected ? 37 : active ? 36 : 46);
        if (slider)
        {
            const int value=choices_.weights[id-static_cast<unsigned>(ActionWeight)];
            Label(x+4,y+8,105,w.text,false,true);
            Fill(x_+SliderX,y+10,SliderW,5,65,61,64);
            if (value>0) Fill(x_+SliderX,y+10,(value*SliderW)/100,5,195,149,76);
            Fill(x_+SliderX-2+(value*SliderW)/100,y+6,5,13,244,203,131);
            Label(x_+290,y+8,28,std::to_wstring(value).c_str(),true,true);
        }
        else if (IsField(w.action)) DrawField(w);
        else Label(x+2,y+6,w.w-4,w.text,true,true);
    }
}
}
