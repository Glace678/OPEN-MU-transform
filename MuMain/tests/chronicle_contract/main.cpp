#include "ChronicleReader.h"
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

void Failures(const std::vector<Bytes>& pages)
{
    Reader inactive;
    Check(!inactive.Receive(pages.front()) && inactive.Text().empty(), "Disabled readers cannot receive");
    for (std::uint8_t reserved : {0xF6,0xF7,0xF8,0xF9,0xFA})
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
        const auto pages=Split(wire); Check(pages.size()>1,"Expected real fragmented fixture");
        Reader player;
        auto req=player.Request("talk 海潮🎐");
        { std::ofstream out(argv[2],std::ios::binary); out.write(reinterpret_cast<const char*>(req.data()),static_cast<std::streamsize>(req.size())); Check(out.good(),"Native request output"); }
        for (const auto& page:pages) Check(player.Receive(page),"Rejected production C# page");
        Check(player.Text()==std::string(expected.begin(),expected.end()),"Unicode roundtrip");
        Check(!player.Receive(pages.back()),"Completed stream cannot accept trailing data");
        auto cue=pages.back(); cue[5]=3; cue[10]=0; cue[11]=0; cue[12]=1;
        Check(player.Receive(cue) && !player.Cue().empty(),"Read a post-combat note for the current session");
        player.Reset(); Check(!player.Receive(cue) && player.Cue().empty(),"Late cue ignored after map or character transition");
        Failures(pages);
        std::cout << pages.size() << " C# pages; " << expected.size() << " text bytes; native request emitted\n";
    }
    catch(const std::exception& ex){ std::cerr<<ex.what()<<'\n'; return 1; }
}
