// Standalone native mathematical/wire fixtures: no original game assets.
// Build as a standalone executable with BMDHDRemaster.cpp and -I MuMain/src/source.
#include "Render/Models/BMDHDRemaster.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
using Bytes=std::vector<std::uint8_t>;
void Need(bool value,const char* reason) { if(!value) throw std::runtime_error(reason); }
void H(Bytes& b,int n) { b.push_back(n&255); b.push_back((n>>8)&255); }
void I(Bytes& b,unsigned n) { for(int i=0;i<4;++i) b.push_back((n>>(i*8))&255); }
void F(Bytes& b,float value) { I(b,std::bit_cast<unsigned>(value)); }
void V(Bytes& b,std::array<float,3> p) { for(const auto x:p) F(b,x); }
void S(Bytes& b,std::string_view name)
{
    b.insert(b.end(),name.begin(),name.end());
    b.insert(b.end(),32-name.size(),0);
}
int Short(const Bytes& b,std::size_t n) { return b.at(n)+(b.at(n+1)<<8); }
float Float(const Bytes& b,std::size_t n)
{
    unsigned x{};
    for(int i=0;i<4;++i) x |= unsigned(b.at(n+i))<<(i*8);
    return std::bit_cast<float>(x);
}
struct Model
{
    Bytes file, skeleton;
};
Model Wire(int repeated=1, bool hard=false, bool external=false, bool staticOnly=false)
{
    Model w;
    auto& b=w.file;
    b={'B','M','D',10};
    S(b,"math_fixture");
    H(b,1); H(b,external?0:2); H(b,external?0:1);
    const std::array<std::array<float,3>,5> points{{
        {0,0,0},{2,0,0},{2,2,0.2f},{0,2,0},{0,1,2}}};
    const std::array<std::array<float,3>,5> normals{{
        {0.15f,0.12f,0.98f},{-0.2f,0,0.98f},{-0.15f,-0.12f,0.98f},{0,-0.2f,0.98f},{0,0,1}}};
    const int count=staticOnly?3:5, normalCount=count+(hard?1:0);
    H(b,count); H(b,normalCount); H(b,count); H(b,staticOnly?repeated:3); H(b,0);
    for(int i=0;i<count;++i) { H(b,i==4); H(b,0xa2ce); V(b,points[i]); }
    for(int i=0;i<normalCount;++i)
    {
        H(b,i==4); H(b,0x9832); V(b,i==count?std::array<float,3>{1,0,0}:normals[i]);
        H(b,i==count?0:i); H(b,0x87ef);
    }
    for(int i=0;i<count;++i) { F(b,points[i][0]/2); F(b,points[i][1]/2); }
    const std::array<std::array<int,3>,3> faces{{{0,1,2},{0,2,3},{0,3,4}}};
    for(int i=0;i<(staticOnly?repeated:3);++i)
    {
        auto face=faces[staticOnly?0:i];
        b.push_back(3); b.push_back(211);
        for(int j=0;j<3;++j)
        {
            for(int k=0;k<3;++k) H(b,hard&&i==1&&j==1&&k==0?count:face[k]);
            H(b,0x1234);
        }
        b.insert(b.end(),38,0x41);
    }
    S(b,"fixture.jpg");
    if(!external)
    {
        auto& tail=w.skeleton;
        H(tail,2); tail.push_back(1);
        V(tail,{2,3,4}); V(tail,{5,6,7});
        for(int i=0;i<2;++i)
        {
            tail.push_back(0); S(tail,i?"joint":"root"); H(tail,i?0:-1);
            V(tail,i?std::array<float,3>{0,0,0}:std::array<float,3>{7,-9,5});
            V(tail,{2,-2,3});
            V(tail,i?std::array<float,3>{0,0,0}:std::array<float,3>{0.4f,0.2f,0.6f});
            V(tail,i?std::array<float,3>{2.0f,1.2f,0.6f}:std::array<float,3>{1,2,3});
        }
        tail.insert(tail.end(),{0x19,0x29,0x39,0x49});
        b.insert(b.end(),tail.begin(),tail.end());
    }
    return w;
}
Bytes UVSeamWire(const Model& scaffold,float normalDegrees,bool physicalGap=false)
{
    auto input=scaffold.file;
    input.resize(42);
    // Duplicate position/normal/UV slots are used by split exporters. Both
    // half-edges are geometrically equal but the second has its own UV island.
    const auto shift=physicalGap?0.00003f:0.f;
    const std::array<std::array<float,3>,6> points{{
        {0,0,0},{2,0,0},{2,2,.2f},{0,0,shift},{2,2,.2f+shift},{0,2,0}}};
    constexpr std::array<std::array<float,2>,6> uv{{{0,0},{1,0},{1,1},{10,0},{11,1},{10,1}}};
    const auto angle=normalDegrees*3.14159265358979323846f/180.f;
    for(int count:{6,6,6,2,0}) H(input,count);
    for(const auto& point:points) { H(input,0); H(input,0); V(input,point); }
    for(int i=0;i<6;++i)
    {
        H(input,0); H(input,0);
        V(input,i<3?std::array<float,3>{0,0,1}:std::array<float,3>{std::sin(angle),0,std::cos(angle)});
        H(input,i); H(input,0);
    }
    for(const auto& tex:uv) { F(input,tex[0]); F(input,tex[1]); }
    for(int chart=0;chart<2;++chart)
    {
        input.push_back(3); input.push_back(0);
        for(int array=0;array<3;++array) { for(int i=0;i<3;++i) H(input,chart*3+i); H(input,0); }
        input.insert(input.end(),38,0);
    }
    S(input,"fixture.jpg");
    input.insert(input.end(),scaffold.skeleton.begin(),scaffold.skeleton.end());
    return input;
}
void CheckUVSeam(const Bytes& dst)
{
    const auto nv=Short(dst,42), nn=Short(dst,44), nu=Short(dst,46), nf=Short(dst,48);
    Need(nv==10&&nn==10&&nu==12&&nf==10,"equivalent UV seam must use two shared edge knots and separate chart UVs");
    const auto uvStart=52+nv*16+nn*20, faceStart=uvStart+nu*8;
    for(int v:{6,7})
    {
        std::array<int,2> usage{}, normal{-1,-1}, uv{-1,-1};
        for(int i=0;i<nf;++i)
            for(int c=0;c<3;++c)
            {
                const auto base=faceStart+i*64;
                if(Short(dst,base+2+2*c)!=v) continue;
                const auto chart=i<5?0:1;
                const int foundNormal=Short(dst,base+10+2*c), foundUV=Short(dst,base+18+2*c);
                Need(usage[chart]==0||(normal[chart]==foundNormal&&uv[chart]==foundUV),
                     "same chart reused an edge position with mismatching shading/UV");
                ++usage[chart]; normal[chart]=foundNormal; uv[chart]=foundUV;
            }
        Need(usage[0]==2&&usage[1]==2,"new positions are not exactly reused on both sides of the UV seam");
        Need(normal[0]==normal[1]&&uv[0]!=uv[1],"smooth normal or independent UV charts not retained");
        const auto u0=Float(dst,uvStart+uv[0]*8), u1=Float(dst,uvStart+uv[1]*8);
        const auto v0=Float(dst,uvStart+uv[0]*8+4), v1=Float(dst,uvStart+uv[1]*8+4);
        Need(std::abs((u1-u0)-10.f)<1e-6f&&std::abs(v1-v0)<1e-6f,
             "linear per-chart UVs crossed between unrelated islands");
        const auto p=52+v*16;
        const auto curve=Float(dst,p+12);
        Need(std::abs(curve-.2f*u0)>1e-4f,"smooth UV split erroneously forced to alpha zero");
    }
}
Bytes UniformLatticeWire(const Model& scaffold)
{
    auto input=scaffold.file;
    // Independent tessellation fixture: one interior chart triangle has all
    // three soft neighbors; native degree 3 should make its 9 uniform parts.
    input.resize(42);
    constexpr std::array<std::array<float,3>,6> points{{
        {0,0,0},{3,0,0},{0,3,0},{0,-3,0},{3,3,0},{-3,0,0}}};
    constexpr std::array<std::array<int,3>,4> faces{{{0,1,2},{1,0,3},{2,1,4},{0,2,5}}};
    for(int count:{6,6,6,4,0}) H(input,count);
    for(const auto& point:points) { H(input,0); H(input,0); V(input,point); }
    for(int i=0;i<6;++i) { H(input,0); H(input,0); V(input,{0,0,1}); H(input,i); H(input,0); }
    for(const auto& point:points) { F(input,point[0]); F(input,point[1]); }
    for(const auto& face:faces)
    {
        input.push_back(3); input.push_back(0);
        for(int i=0;i<3;++i) { for(auto v:face) H(input,v); H(input,0); }
        input.insert(input.end(),38,0);
    }
    S(input,"fixture.jpg");
    input.insert(input.end(),scaffold.skeleton.begin(),scaffold.skeleton.end());
    return input;
}
Bytes CrossBoneWire(bool reverse,bool bend,bool degreeTwo)
{
    Bytes b{'B','M','D',10};
    S(b,"cross_bone_math_fixture");
    H(b,degreeTwo?2:1); H(b,3); H(b,1);
    const std::array<std::array<float,3>,8> pos{{
        {0,0,0},{2,0,0},{2,2,.2f},{0,2,0},{-.5f,-.5f,-.25f},{3,3,.5f},{-.5f,-.5f,-.25f},{3,3,.5f}}};
    const std::array<int,8> node{2,2,1,1,1,1,2,2};
    const std::array<std::array<float,3>,4> normal{{
        {.15f,.12f,.98f},{-.2f,0,.98f},{-.15f,-.12f,.98f},{0,-.2f,.98f}}};
    auto face=[&](std::array<int,3> tri)
    {
        if(reverse) std::swap(tri[0],tri[2]);
        b.push_back(3); b.push_back(0);
        for(int i=0;i<3;++i) { for(int n:tri) H(b,n); H(b,0); }
        b.insert(b.end(),38,0);
    };
    for(int count:{8,4,4,2,0}) H(b,count);
    for(int i=0;i<8;++i) { H(b,node[i]); H(b,0); V(b,pos[i]); }
    for(int i=0;i<4;++i) { H(b,node[i]); H(b,0); V(b,normal[i]); H(b,i); H(b,0); }
    for(int i=0;i<4;++i) { F(b,pos[i][0]/2); F(b,pos[i][1]/2); }
    face({0,1,2}); face({0,2,3}); S(b,"fixture.jpg");
    if(degreeTwo)
    {
        // 23,995 fixed triangles reserve only three extra slots. Degree 3
        // cannot fit, but degree 2 can share the exact off-rig midpoint.
        for(int count:{3,3,3,23995,1}) H(b,count);
        for(int i=0;i<3;++i) { H(b,0); H(b,0); V(b,pos[i]); }
        for(int i=0;i<3;++i) { H(b,0); H(b,0); V(b,normal[i]); H(b,i); H(b,0); }
        for(int i=0;i<3;++i) { F(b,pos[i][0]/2); F(b,pos[i][1]/2); }
        for(int i=0;i<23995;++i) face({0,1,2});
        S(b,"ballast_fixture.jpg");
    }
    H(b,2); b.push_back(0);
    for(int i=0;i<3;++i)
    {
        b.push_back(0); S(b,i==0?"root":(i==1?"alias1":"alias2")); H(b,i==0?-1:0);
        V(b,{0,0,0}); V(b,{1,-2,3});
        V(b,{0,0,0}); V(b,i==2&&bend?std::array<float,3>{1.4f,0,2.7f}:std::array<float,3>{0,0,.4f});
    }
    return b;
}
Bytes TwoMeshWire(const Model& fixture)
{
    // Slot 1 of Monster52 is index-driven at runtime.
    auto input=fixture.file;
    input.resize(input.size()-fixture.skeleton.size());
    input.insert(input.end(),fixture.file.begin()+42,fixture.file.end()-fixture.skeleton.size());
    input[36]=2;
    input.insert(input.end(),fixture.skeleton.begin(),fixture.skeleton.end());
    return input;
}
Bytes WrapEncrypted(const Bytes& plain)
{
    // Independent wire wrapper with a known nonzero ignored outer tail.
    constexpr unsigned key[16]={209,115,82,246,210,154,203,39,62,175,89,49,55,179,231,162};
    Bytes b{'B','M','D',12};
    I(b,static_cast<unsigned>(plain.size()-4));
    unsigned rolling=94;
    for(std::size_t i=4;i<plain.size();++i)
    {
        const auto v=((plain[i]+rolling)%256)^key[(i-4)%16];
        b.push_back(static_cast<std::uint8_t>(v));
        rolling=(v+61)%256;
    }
    b.insert(b.end(),{0xbb,0xf1,0x2d});
    return b;
}
Bytes UnwrapEncrypted(const Bytes& in)
{
    Bytes plain{'B','M','D',10};
    unsigned rolling=94;
    for(std::size_t i=8;i<in.size()-3;++i)
    {
        constexpr unsigned key[16]={209,115,82,246,210,154,203,39,62,175,89,49,55,179,231,162};
        plain.push_back(((in[i]^key[(i-8)%16])+256-rolling)%256);
        rolling=(in[i]+61)%256;
    }
    return plain;
}
void CheckRefinement(const Model& fixture, const Bytes& dst)
{
    const auto nv=Short(dst,42), nn=Short(dst,44), nu=Short(dst,46), nf=Short(dst,48);
    Need(nv==9&&nn==9&&nu==9&&nf==11,"expected 2 shared PN edge samples, 2 patch centers, unchanged articulated face");
    Need(std::equal(fixture.skeleton.rbegin(),fixture.skeleton.rend(),dst.rbegin()),"action and bone bytes must survive verbatim");
    Need(std::equal(fixture.file.begin()+52,fixture.file.begin()+52+5*16,dst.begin()+52),"existing positions/padding must stay exact");
    const auto n0=52+nv*16, u0=n0+nn*20, f0=u0+nu*8;
    for(int i=5;i<nv;++i)
    {
        const auto vertex=52+16*i, normal=n0+20*i;
        const auto x=Float(dst,vertex+4), y=Float(dst,vertex+8), z=Float(dst,vertex+12);
        Need(x>=0&&x<=2&&y>=0&&y<=2&&z>=0&&z<=.2f,"new vertex escaped original rigid-space box");
        Need(Short(dst,vertex)==0&&Short(dst,normal)==0&&Short(dst,normal+16)==i,"normal skin or BindVertex mismatch");
        const auto length=std::hypot(Float(dst,normal+4),Float(dst,normal+8),Float(dst,normal+12));
        Need(std::abs(length-1)<1e-6f,"non-unit PN normal");
    }
    // The authored closed edge is sampled just once per knot, referenced by
    // both faces; unlike a blind per-face split, neither side can crack.
    int sharedUse[2]{0,0};
    for(int i=0;i<nf;++i)
        for(int j=0;j<3;++j)
        {
            const auto id=Short(dst,f0+i*64+2+2*j);
            if(id==5||id==6) ++sharedUse[id-5];
        }
    Need(sharedUse[0]==4&&sharedUse[1]==4,"shared edge does not reuse the same vertices");
    const auto last=f0+(nf-1)*64;
    Need(Short(dst,last+2)==0&&Short(dst,last+4)==3&&Short(dst,last+6)==4,
         "mixed-bone triangle must preserve original topology");
    const auto refinedEdgeU=Float(dst,u0+5*8);
    Need(std::abs(refinedEdgeU-2.f/3.f)<1e-6f||std::abs(refinedEdgeU-1.f/3.f)<1e-6f,
         "edge UV not evaluated at original linear barycentric position");
    const float edgeZ=Float(dst,52+5*16+12);
    Need(std::abs(edgeZ-.2f*refinedEdgeU)>1e-4f,"expect genuine PN cubic curvature rather than a flat edge subdivision");
}
}

int main()
{
    try
    {
        auto source=Wire();
        Bytes first, second, encrypted;
        std::string error;
        auto Verify=[&](const Bytes& wire,std::string_view context,std::span<const std::uint8_t> rig,Bytes& out)
        {
            if(!mu::hd::RemasterBmd(wire,context,rig,out,error)) throw std::runtime_error(error);
        };
        Verify(source.file,"Data/Monster/fixture.bmd",{},first);
        CheckRefinement(source,first);
        Need(mu::hd::RemasterBmd(source.file,"Monster/fixture.bmd",{},second,error)&&first==second,
             "native transform is not deterministic");
        Verify(WrapEncrypted(source.file),"NPC/fixture.bmd",{},encrypted);
        Need(UnwrapEncrypted(encrypted)==first&&encrypted[3]==12&&encrypted.back()==0x2d,
             "encrypted payload, version or outer trailer was not faithfully maintained");

        auto hard=Wire(1,true);
        Verify(hard.file,"Monster/fixture.bmd",{},second);
        Need(Short(second,42)==7&&Short(second,48)==7,"authored crease needs intact edge + per-face internal sampling");

        auto equipment=Wire(1,false,true);
        Need(!mu::hd::RemasterBmd(equipment.file,"Player\\ArmorClass01.bmd",{},second,error)&&!error.empty(),
             "wearable unexpectedly accepted without Player palette");
        Verify(equipment.file,"Player/ArmorClass01.bmd",source.file,second);
        Need(Short(second,42)==9&&Short(second,46)==9,"wearable failed to apply supplied Player palette");

        auto heavy=Wire(8001,false,false,true);
        Need(mu::hd::RemasterBmd(heavy.file,"Monster/fixture.bmd",{},second,error)&&second==heavy.file,
             "triangle budget should force order-one preserve fallback");

        Verify(UniformLatticeWire(source),"Monster/fixture.bmd",{},second);
        Need(Short(second,42)==16&&Short(second,48)==24,"all-soft central face lost the order-three lattice");

        const auto two=TwoMeshWire(source);
        Verify(two,"Data\\Monster\\Monster52.bmd",{},second);
        const auto lockedOffset=42+10+9*16+9*20+9*8+11*64+32;
        const auto beforeSlotBytes=10+5*16+5*20+5*8+3*64+32;
        Need(std::equal(two.begin()+42+beforeSlotBytes,two.begin()+42+2*beforeSlotBytes,
                        second.begin()+lockedOffset),"programmatic wave mesh bytes changed");

        for(bool reverse:{false,true})
        {
            const auto equivalent=CrossBoneWire(reverse,false,true);
            Verify(equivalent,"Monster/rigid-alias-fixture.bmd",{},second);
            Need(Short(second,42)==9&&Short(second,48)==4,"equivalent sibling bones did not refine");
            Need(Short(second,52+8*16)==1,"edge midpoint tie did not choose lower bone regardless of winding");
            const auto normalOffset=52+9*16+4*20;
            Need(Short(second,normalOffset)==1&&Short(second,normalOffset+16)==8,
                 "cross-bone edge endpoint normal binding did not follow dominant bone");
            Verify(CrossBoneWire(reverse,false,false),"NPC/rigid-alias-fixture.bmd",{},second);
            Need(Short(second,42)==12&&Short(second,48)==10,"degree-three cross-bone patch should refine");
            const auto curves=Short(second,42);
            int assigned1=0,assigned2=0;
            for(int j=8;j<curves;++j)
                (Short(second,52+j*16)==1?assigned1:assigned2)++;
            Need(assigned1==3&&assigned2==1,"center ties and strict max barycentric bone assignment disagree");
        }
        const auto extreme=CrossBoneWire(false,true,false);
        Verify(extreme,"Monster/articulated-fixture.bmd",{},second);
        Need(second==extreme,"extreme relative bone bend must leave original mixed faces byte-identical");

        Verify(UVSeamWire(source,42),"Monster/smooth-uv-fixture.bmd",{},second);
        CheckUVSeam(second);
        Verify(UVSeamWire(source,72),"Monster/hard-uv-fixture.bmd",{},second);
        Need(Short(second,42)==8&&Short(second,48)==6,"hard UV seam must not enable soft edge rounding");
        Verify(UVSeamWire(source,42,true),"Monster/gapped-uv-fixture.bmd",{},second);
        Need(Short(second,42)==8&&Short(second,48)==6,"existing physical gap must not be bridged");

        const auto verified=second;
        auto broken=source.file;
        broken.resize(58);
        Need(!mu::hd::RemasterBmd(broken,"Monster/fixture.bmd",{},second,error)&&second==verified,
             "invalid original unexpectedly modified caller output");
        std::cout<<"14 native PN/BMD fixture cases passed\n";
    }
    catch(const std::exception& e)
    {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
