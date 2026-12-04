#include <array>
#include <cstdint>
#include <deque>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
// Deliberately mimic the classic Windows header macros after loading standard headers.
#define min(a,b) forbidden_unparenthesized_min_macro(a,b)
#define max(a,b) forbidden_unparenthesized_max_macro(a,b)
#include "Network/Server/SoloItemSheet.h"
#undef max
#undef min

using namespace Network::SoloSheet;
using V = std::vector<std::uint8_t>;
static void Check(bool assertion,const char* why) { if(!assertion) throw std::runtime_error(why); }
static void W16(V& b,std::size_t i,unsigned n){b.at(i)=n&255;b.at(i+1)=(n>>8)&255;}
static V Frame(int kind,unsigned total,unsigned off,unsigned count,std::size_t payload)
{
    V b(12+payload); b[0]=0xc2; b[1]=static_cast<std::uint8_t>(b.size()>>8); b[2]=static_cast<std::uint8_t>(b.size());
    b[3]=0xfa;b[4]=static_cast<std::uint8_t>(kind);b[5]=1;W16(b,6,total);W16(b,8,off);W16(b,10,count);return b;
}
static void Boundaries()
{
    SkillSheet skills;auto first=Frame(2,2,0,1,24);W16(first,12,5);W16(first,14,19);
    auto second=Frame(2,2,1,1,24);W16(second,12,8);W16(second,16,17);
    Check(skills.Receive(first)&&!skills.Find(5),"partial skill catalog visible");
    Check(skills.Receive(second)&&skills.Find(5)->damage==19&&skills.Find(8)->mana==17,"complete catalog");
    Check(!skills.Receive(second)&&skills.Find(5),"out-of-order chunk replaced coherent catalog");
    for(size_t n=0;n<first.size();++n) Check(!skills.Receive(Bytes(first).first(n))&&skills.Find(5),"truncated skill packet");
    Check(skills.Receive(first),"restart staging"); auto duplicate=second;W16(duplicate,12,5);
    Check(!skills.Receive(duplicate)&&skills.Find(8),"duplicate skill id");
    auto bad=first;W16(bad,6,651);Check(!skills.Receive(bad),"unsupported skill count");
    auto full=Frame(2,0,0,0,0);Check(skills.Receive(full)&&!skills.Find(5),"empty reset");
    ItemSheet items; V item=Frame(3,1,0,1,30);item[12]=5;item[13]=3;item[16]=17;W16(item,18,321);W16(item,36,1);
    Check(MinimumClassStep(0x4000,0,3)==2&&MinimumClassStep(0,0x20,5)==3&&MinimumClassStep(0,1,4)==1&&MinimumClassStep(0,0,9)==0,"class mask");
    Check(items.Receive(item),"item quote"); V key{3,0,0,210,0};Check(items.Find(key)&&(*items.Find(key))[0]==321,"item identity durability normalization");
    key[2]=1;Check(!items.Find(key),"upgrade must not reuse quote");key[2]=0;
    for(size_t n=0;n<item.size();++n) Check(!items.Receive(Bytes(item).first(n))&&items.Find(key),"truncated item packet corrupted cache");
    auto wrong=item;wrong[12]=6;Check(!items.Receive(wrong),"wrong item width");
    HeroSheet hero;auto player=Frame(4,1,0,1,60);W16(player,12+12*4,420);
    Check(hero.Receive(player)&&hero.Resolve(12,0)==420,"character defense");player[2]--;Check(!hero.Receive(player)&&hero.Resolve(12,0)==420,"hero length");
    skills.Reset();items.Reset();hero.Reset();Check(!items.Find(key)&&hero.Resolve(12,77)==77,"legacy restored");
}
static void RealWire(const char* path)
{
    std::ifstream bin(path,std::ios::binary);std::ifstream oracle(std::string(path)+".txt");
    Check(bool(bin)&&bool(oracle),"missing .NET fixture or oracle");
    V bytes((std::istreambuf_iterator<char>(bin)),{}); SkillSheet skills; ItemSheet items; HeroSheet hero; std::size_t p=0; int nskills=0,nitems=0;
    while (p<bytes.size())
    {
        Check(bytes.size()-p>=12,"partial fixture header");const auto n=static_cast<std::size_t>((unsigned(bytes[p+1])<<8)|bytes[p+2]);
        Check(n>=12&&n<=bytes.size()-p,"partial fixture frame");const Bytes frame(bytes.data()+p,n);p+=n;
        if(frame[4]==2) Check(skills.Receive(frame),"C# skill packet");
        else if(frame[4]==3) Check(items.Receive(frame),"C# item packet");
        else if(frame[4]==4) Check(hero.Receive(frame),"C# hero packet");
        else Check(false,"unexpected fixture type");
    }
    std::string line;
    while(std::getline(oracle,line))
    {
        std::istringstream s(line);char kind;s>>kind;
        if(kind=='S')
        {
            int id;s>>id;auto x=skills.Find(id);Check(x!=nullptr,"missing skill");
            for(int actual:{x->damage,x->mana,x->ag,x->need.level,x->need.strength,x->need.agility,x->need.vitality,x->need.energy,x->need.command,x->delayMs})
            {int value=-1;s>>value;Check(actual==value,"skill fields disagree");}++nskills;
        }
        else if(kind=='H')
        {
            for(unsigned i=0;i<15;i++){int value=-1;s>>value;Check(hero.Resolve(i,-1)==value,"character panel differs");}
        }
        else
        {
            std::string hex;s>>hex;V key;for(size_t i=0;i<hex.size();i+=2) key.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i,2),nullptr,16)));
            auto x=items.Find(key);Check(x!=nullptr,"missing item");for(int actual:*x)
            {int value=-1;s>>value;Check(actual==value,"item fields disagree");}++nitems;
        }
        Check(bool(s),"incomplete fixture oracle");
    }
    Check(nskills>250&&nitems>1200,"unexpectedly small production fixture");
    std::cout<<"C# -> C++: "<<nskills<<" skills, "<<nitems<<" item instances, authoritative hero sheet\n";
}
int main(int argc,char** argv)
{
    try{Boundaries();if(argc==2)RealWire(argv[1]);std::cout<<"SoloTides contract passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
