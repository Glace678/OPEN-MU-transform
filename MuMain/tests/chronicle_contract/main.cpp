#include "ChronicleReader.h"
#include "UI/NewUI/Dialogs/ChronicleControls.h"
#include "Core/Input/FocusNavigator.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace
{
using Network::Chronicle::Reader;
using Bytes = std::vector<std::uint8_t>;

void Check(bool ok, const char* why)
{
    if (!ok) throw std::runtime_error(why);
}
Bytes File(const std::string& name)
{
    std::ifstream in(name, std::ios::binary); Check(in.good(), "Cannot read fixture");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
std::vector<Bytes> Split(const Bytes& f)
{
    std::vector<Bytes> pages;
    std::size_t off = 0;
    while (off != f.size())
    {
        Check(f.size()-off >= Network::Chronicle::Header, "Fixture header incomplete");
        const auto n = (std::size_t(f[off+1]) << 8) | f[off+2];
        Check(n >= Network::Chronicle::Header && n <= f.size()-off, "Fixture frame incomplete");
        pages.emplace_back(f.begin()+off, f.begin()+off+n); off += n;
    }
    return pages;
}

void DirectorControls()
{
    using namespace UI::Chronicle;
    Choices s;
    s.scope=2; s.slot=7;
    Check(Command(Action::NewWorld,s) == L"new realm 7", "Timeline buttons configure a real slot");
    SetPreset(s,Action::MysteryPreset);
    s.genre=L"雨夜 | 邮差";
    SetWeight(s,Action::ActionWeight,ScaleWeight(30,10,100));
    Check(Command(Action::ApplyGenre,s) == L"genre 雨夜   邮差 | 20,55,95,30","Preset and slider arrange the typed mix safely");
    s.dialogue=L"海潮🎐";
    Check(Command(Action::Speak,s)==L"talk 海潮🎐", "Text field forwards the player's actual words");
    s.companion=true;
    Check(Command(Action::Speak,s)==L"companion 海潮🎐", "Companion target is selectable");
    s.dialogue=L" ";
    Check(Command(Action::Speak,s).empty(), "Blank dialogue is not sent");
    Core::Input::FocusRegistry focus;
    int owner{};
    focus.BeginFrame();
    focus.Register(&owner,1,0,0,100,22,true,true);
    focus.Register(&owner,2,0,26,100,22);
    focus.EndFrame();
    Check(!focus.Move(Core::Input::FocusDirection::Right) && focus.Current()->id==1 &&
        focus.TakeHorizontalAdjustment(&owner,1)==1 && focus.TakeHorizontalAdjustment(&owner,1)==0,
        "Right adjusts the focused slider once without moving its focus");
    Check(focus.Move(Core::Input::FocusDirection::Down) && focus.Current()->id==2,"Vertical navigation leaves the slider");
}

// A single wire request is still active, but completed reading is scoped to its UI page.
void ReplyFeeds(const std::vector<Bytes>& pages)
{
    using Network::Chronicle::Feed;
    constexpr auto header=Network::Chronicle::Header;
    Reader reader;
    const auto request=reader.Request("@zh-CN talk tide");
    Check(!request.empty() && reader.Pending(Feed::Journal),"Witness request owns the journal");
    for(const auto& p:pages) Check(reader.Receive(p),"Load the conversation from real C# bytes");
    const auto original=reader.Text(Feed::Journal);
    auto reply=[&](std::string_view cmd,Feed feed,std::string_view line)
    {
        auto call=reader.Request(cmd);
        Check(!call.empty() && reader.Pending(feed),"Requested feed owns the pending stream");
        auto b=pages.back();
        b.resize(header+line.size());
        b[1]=static_cast<std::uint8_t>(b.size()>>8);
        b[2]=static_cast<std::uint8_t>(b.size());
        std::copy_n(call.begin()+6,4,b.begin()+6);
        b[10]=0; b[11]=0; b[12]=1;
        std::copy(line.begin(),line.end(),b.begin()+header);
        return b;
    };
    const auto metrics=reply("@zh-CN MODELS",Feed::Models,"route usage");
    Check(reader.Text(Feed::Journal)==original && reader.Text(Feed::Models).empty() &&
        !reader.Pending(Feed::Journal),"Loading metrics does not overwrite the journal");
    Check(reader.Receive(metrics) && reader.Text(Feed::Models)=="route usage","Model replies stay in the model page");
    const auto company=reply("@zh-CN companion hold",Feed::Company,"hold confirmed");
    Check(!reader.Receive(metrics) && reader.Receive(company) &&
        reader.Text(Feed::Models)=="route usage" && reader.Text(Feed::Company)=="hold confirmed",
        "Companion controls and model counters do not share a buffer");
    Check(reader.Receive(reply("@zh-CN companion the tide",Feed::Journal,"a private companion line")) &&
        reader.Text(Feed::Journal)=="a private companion line" && reader.Text(Feed::Company)=="hold confirmed",
        "A private companion conversation never populates the public-stage panel");
    auto switched=reader.Request("@zh-CN start realm 2");
    Check(!switched.empty() && reader.Text(Feed::Journal).empty() && reader.Text(Feed::Models).empty() &&
        reader.Text(Feed::Company).empty() && !reader.Receive(company),"Timeline transition clears every page and rejects late replies");
    reader.Reset();
    Check(!reader.Pending() && !reader.Receive(metrics),"Character reset drops old responses in all feeds");
}

void Failures(const std::vector<Bytes>& pages)
{
    Reader inactive;
    Check(!inactive.Receive(pages.front()) && inactive.Text().empty(), "Disabled readers cannot receive");
    for (const auto reserved : std::array<std::uint8_t,5>{0xF6,0xF7,0xF8,0xF9,0xFA})
    {
        for(std::uint8_t subtype=0;subtype<=4;++subtype)
        {
            Reader r; r.Request("status"); auto b=pages.front(); b[3]=reserved; b[4]=subtype;
            Check(!r.Receive(b) && r.Text().empty(), "Legacy traffic leaked into narrative");
        }
    }
    Reader r; r.Request("status"); Check(r.Receive(pages.front()),"First partial view"); r.Reset();
    Check(!r.Receive(pages.back()) && r.Text().empty(),"No stale text after character change");
    r.Request("status"); Check(!r.Receive(pages.front()),"No stale stream after new request");
    Reader missing; missing.Request("status"); Check(!missing.Receive(pages[1]),"Missing first page");
    Reader repeat; repeat.Request("status"); repeat.Receive(pages[0]); Check(!repeat.Receive(pages[0]) && repeat.Text().empty(),"No duplicated chunk");
    for(auto index : {1,10,12,13})
    {
        Reader f; f.Request("status"); auto bad=pages.front(); bad[static_cast<std::size_t>(index)]=0xff;
        Check(!f.Receive(bad) && f.Text().empty(),"Reject malformed length/index/flag/Unicode");
    }
    for(std::size_t n=0;n<pages.front().size();++n)
    {
        Reader f; f.Request("status"); Check(!f.Receive(std::span(pages.front()).first(n)), "Truncation accepted");
    }
    Check(Network::Chronicle::SafePrefix("xy\xF0\x9F\x8C\x8Az",5)==2,"Scalar cut");
    for (std::string_view invalid : {"\xC0\xAF","\xED\xA0\x80","\xF4\x90\x80\x80","\x80"})
        Check(Network::Chronicle::SafePrefix(invalid,8)==0,"Noncanonical UTF-8");
}
}

int main(int argc, char** argv)
{
    try
    {
        Check(argc==3,"Expected .bin and request output");
        const auto wire=File(argv[1]), expected=File(std::string(argv[1])+".txt");
        auto pages=Split(wire); Check(pages.size()>2,"Expected status and real fragmented fixture");
        const auto panel=pages.front();
        pages.erase(pages.begin());
        Reader player;
        auto req=player.Request("@zh-CN talk 海潮🎐");
        Check(player.Receive(panel) && player.Panel()[0]=="第七卷 · 暮钟🎐" && player.Panel()[2]=="当前目标：守誓","Typed world header");
        auto malformed=panel; malformed[13]=255;
        Check(!player.Receive(malformed) && player.Panel()[0]=="第七卷 · 暮钟🎐","Malformed panel cannot overwrite header");
        { std::ofstream out(argv[2],std::ios::binary); out.write(reinterpret_cast<const char*>(req.data()),static_cast<std::streamsize>(req.size())); Check(out.good(),"Native request output"); }
        for (const auto& page:pages) Check(player.Receive(page),"Rejected production C# page");
        Check(player.Text()==std::string(expected.begin(),expected.end()),"Unicode roundtrip");
        Check(!player.Receive(pages.back()),"Completed stream cannot accept trailing data");
        auto cue=pages.back(); cue[5]=3; cue[10]=0; cue[11]=0; cue[12]=1;
        Check(player.Receive(cue) && !player.Cue().empty(),"Read a post-combat note for the current session");
        player.Reset(); Check(!player.Receive(cue) && player.Cue().empty() && player.Panel()[0].empty() && !player.Receive(panel),
            "Late text and header ignored after map or character transition");
        Failures(pages);
        ReplyFeeds(pages);
        DirectorControls();
        std::cout << pages.size() << " C# pages; " << expected.size() << " text bytes; native request emitted\n";
    }
    catch(const std::exception& ex){ std::cerr<<ex.what()<<'\n'; return 1; }
}
