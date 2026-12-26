// 职责：按原材质、动画和骨骼约束细分旧 BMD 模型。
// 入口：RemasterBmd 与解析/三角网格阶段。
// 上游：MuHDCore 的缓存和离线烘焙器。
// 下游：写出兼容原格式的 BMD 网格；不调用渲染代码。
// 不变量：固定宽度小端字段、未重制的原始记录和动画轨道保持原字节。
#include "BMDHDRemaster.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace mu::hd
{
namespace
{
using Byte = std::uint8_t;
using Bytes = std::vector<Byte>;
using View = std::span<const Byte>;
constexpr std::size_t maxBytes = 128 * 1024 * 1024;
constexpr int maxBones = 200;
constexpr int vertexBudget = 12'000, normalBudget = 12'000, uvBudget = 32'767, triangleBudget = 24'000;
constexpr double weldTolerance = 1e-4, soft = 0.85;
constexpr double creaseCos = 0.5735764363510460; // cos 55°
bool HasKnownBoneOverride(int index)
{
    // ZzzBMD::Animation treats root lock and BoneHead as exceptional.
    // These are every BoneHead value assigned by current gameplay call sites
    // (ZzzOpenData/ZzzCharacter/GOBoid), independent of the BMD track data.
    switch(index)
    {
        case 0: case 3: case 5: case 6: case 7: case 16: case 19: case 20: return true;
        default: return false;
    }
}

struct V
{
    double x{}, y{}, z{};
    double operator[](int axis) const
    {
        if (axis == 0) return x;
        if (axis == 1) return y;
        return z;
    }
    double& operator[](int axis)
    {
        if (axis == 0) return x;
        if (axis == 1) return y;
        return z;
    }
    V operator+(V b) const { return {x + b.x, y + b.y, z + b.z}; }
    V operator-(V b) const { return {x - b.x, y - b.y, z - b.z}; }
    V operator*(double s) const { return {x * s, y * s, z * s}; }
};
double Dot(V a, V b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
V Cross(V a, V b) { return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x}; }
double Length(V a) { return std::hypot(a.x, a.y, a.z); }
V Unit(V a)
{
    const auto n = Length(a);
    return n > 0.0 ? a * (1.0 / n) : V{};
}
struct Matrix
{
    std::array<V, 3> r{{{1,0,0}, {0,1,0}, {0,0,1}}};
    V t{};
    V Normal(V n) const { return {Dot(r[0],n), Dot(r[1],n), Dot(r[2],n)}; }
    V Point(V p) const { return Normal(p) + t; }
    V InverseNormal(V n) const
    {
        return r[0]*n.x + r[1]*n.y + r[2]*n.z;
    }
    V InversePoint(V p) const { return InverseNormal(p - t); }
};
Matrix FromEuler(V e,V p)
{
    const auto cx=std::cos(e.x), sx=std::sin(e.x), cy=std::cos(e.y), sy=std::sin(e.y),
               cz=std::cos(e.z), sz=std::sin(e.z);
    return {{{{cy*cz,sx*sy*cz-cx*sz,cx*sy*cz+sx*sz}, {cy*sz,sx*sy*sz+cx*cz,cx*sy*sz-sx*cz},
               {-sy,sx*cy,cx*cy}}}, p};
}
Matrix Concat(const Matrix& a, const Matrix& b)
{
    Matrix m;
    for (int i=0;i<3;++i)
        m.r[i] = b.InverseNormal(a.r[i]);
    m.t = a.Point(b.t);
    return m;
}
[[noreturn]] void Fail(const char* err) { throw std::runtime_error(err); }
void Require(bool ok,const char* err) { if (!ok) Fail(err); }
int Check(int n,int max,const char* err) { Require(n >= 0 && n <= max,err); return n; }
int Index(int n,int max,const char* err) { Require(n >= 0 && n < max,err); return n; }

struct Reader
{
    View data;
    std::size_t at{};
    View Take(std::size_t count)
    {
        Require(count <= data.size() - at,"truncated BMD field");
        const auto part=data.subspan(at,count);
        at+=count;
        return part;
    }
    int U8() { return Take(1)[0]; }
    int S16()
    {
        auto p=Take(2);
        return std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(p[0] | (p[1]<<8)));
    }
    static std::uint32_t U32At(View p)
    {
        return std::uint32_t(p[0]) | (std::uint32_t(p[1])<<8) | (std::uint32_t(p[2])<<16) | (std::uint32_t(p[3])<<24);
    }
    double F32()
    {
        const auto f=std::bit_cast<float>(U32At(Take(4)));
        Require(std::isfinite(f),"nonfinite BMD vector");
        return f;
    }
    V Vec() { return {F32(),F32(),F32()}; }
};
void Append(Bytes& b, View p) { b.insert(b.end(), p.begin(), p.end()); }
void U16(Bytes& b,int n)
{
    const auto x=static_cast<std::uint16_t>(n);
    b.push_back(static_cast<Byte>(x));
    b.push_back(static_cast<Byte>(x>>8));
}
void U32(Bytes& b,std::uint32_t v)
{
    for (int i=0;i<4;++i) b.push_back(static_cast<Byte>(v>>(i*8)));
}
double ToF32(double x)
{
    const auto f=static_cast<float>(x);
    Require(std::isfinite(f),"generated BMD vector exceeds float32");
    return f;
}
V ToF32(V v) { return {ToF32(v.x),ToF32(v.y),ToF32(v.z)}; }
void F32(Bytes& b,double x) { U32(b,std::bit_cast<std::uint32_t>(static_cast<float>(ToF32(x)))); }
void Vec(Bytes& b,V p) { for(int i=0;i<3;++i) F32(b,p[i]); }

Bytes MapCrypt(View a, bool encrypt)
{
    // Exact MapFileEncrypt / MapFileDecrypt recurrence, independent of native
    // sizeof(long), OpenGL and game globals.
    constexpr std::array<Byte,16> key{0xd1,0x73,0x52,0xf6,0xd2,0x9a,0xcb,0x27,
                                       0x3e,0xaf,0x59,0x31,0x37,0xb3,0xe7,0xa2};
    Bytes b(a.size());
    Byte rolling=0x5e;
    for (std::size_t i=0;i<a.size();++i)
    {
        if (encrypt)
            b[i]=Byte(Byte(a[i]+rolling)^key[i&15]);
        else
            b[i]=Byte((a[i]^key[i&15])-rolling);
        rolling=Byte((encrypt ? b[i] : a[i])+0x3d);
    }
    return b;
}

using UV = std::array<double,2>;
struct Vertex { int bone; V p; };
struct Normal { int bone; V n; int bind; };
struct Corner { int v,n,u; };
struct Face { std::array<Corner,4> corn{}; int size{}; View raw; };
struct Mesh
{
    int texture{};
    View baseVertices,baseNormals,baseUVs,textureName;
    std::vector<Vertex> vertices;
    std::vector<Normal> normals;
    std::vector<UV> uv;
    std::vector<Face> faces;
};
struct Model
{
    Bytes decrypted;
    View header, tail, trailer;
    int version{}, countBones{};
    std::vector<Mesh> meshes;
    std::array<Matrix,maxBones> rest{};
    std::array<bool,maxBones> dummy{};
    std::array<int,maxBones> equivalent{};
};
View UnpackPayload(View input, Model& result)
{
    Require(input.size() >= 4 && input.size() <= maxBytes && input[0]=='B' && input[1]=='M' && input[2]=='D',
            "invalid BMD header or size");
    result.version = input[3];
    View payload;
    if (result.version==0x0a)
        payload=input.subspan(4);
    else if (result.version==0x0c)
    {
        Require(input.size() >= 8,"truncated fixed-width encrypted BMD length");
        const auto length=Reader::U32At(input.subspan(4,4));
        Require(length > 0 && length <= input.size()-8,"invalid fixed-width encrypted BMD length");
        result.decrypted=MapCrypt(input.subspan(8,length),false);
        payload=result.decrypted;
        result.trailer=input.subspan(8+length);
    }
    else
        Fail("unsupported BMD version");
    return payload;
}

Mesh ReadMesh(Reader& r, int meshCount)
{
    Mesh m;
    const auto nv=Check(r.S16(),15000,"invalid BMD vertex count");
    const auto nn=Check(r.S16(),15000,"invalid BMD normal count");
    const auto nu=Check(r.S16(),32767,"invalid BMD UV count");
    const auto nf=Check(r.S16(),32767,"invalid BMD face count");
    m.texture=Index(r.S16(),meshCount,"invalid BMD material slot");
    m.baseVertices=r.Take(std::size_t(nv)*16);
    Reader vr{m.baseVertices};
    for(int j=0;j<nv;++j)
    {
        const auto bone=Index(vr.S16(),maxBones,"invalid BMD vertex bone");
        vr.Take(2);
        m.vertices.push_back({bone,vr.Vec()});
    }
    m.baseNormals=r.Take(std::size_t(nn)*20);
    Reader nr{m.baseNormals};
    for(int j=0;j<nn;++j)
    {
        const auto bone=Index(nr.S16(),maxBones,"invalid BMD normal bone");
        nr.Take(2);
        const auto n=nr.Vec();
        const auto bind=Index(nr.S16(),nv,"invalid BMD normal BindVertex");
        nr.Take(2);
        m.normals.push_back({bone,n,bind});
    }
    m.baseUVs=r.Take(std::size_t(nu)*8);
    Reader ur{m.baseUVs};
    for(int j=0;j<nu;++j)
        m.uv.push_back({ur.F32(),ur.F32()});
    for(int j=0;j<nf;++j)
    {
        Face f; f.raw=r.Take(64);
        Reader fr{f.raw};
        f.size=fr.U8();
        Require(f.size==3 || f.size==4,"invalid BMD polygon size");
        fr.U8();
        for(int k=0;k<4;++k)
        {
            const auto id=fr.S16();
            if(k<f.size) f.corn[k].v=Index(id,nv,"invalid BMD face vertex");
        }
        for(int k=0;k<4;++k)
        {
            const auto id=fr.S16();
            if(k<f.size) f.corn[k].n=Index(id,nn,"invalid BMD face normal");
        }
        for(int k=0;k<4;++k)
        {
            const auto id=fr.S16();
            if(k<f.size) f.corn[k].u=Index(id,nu,"invalid BMD face UV");
        }
        m.faces.push_back(f);
    }
    m.textureName=r.Take(32);
    return m;
}

std::vector<int> ReadActionKeyCounts(Reader& r, int actionCount)
{
    std::vector<int> actions;
    for(int i=0;i<actionCount;++i)
    {
        const auto keys=Check(r.S16(),16'384,"invalid BMD animation key count");
        actions.push_back(keys);
        if(r.U8())
            for(int k=0;k<keys;++k) r.Vec();
    }
    return actions;
}

Matrix ReadRestTrack(Reader& r, int keys)
{
    V position{};
    V euler{};
    for (int key = 0; key < keys; ++key)
    {
        const auto value = r.Vec();
        if (key == 0) position = value;
    }
    for (int key = 0; key < keys; ++key)
    {
        const auto value = r.Vec();
        if (key == 0) euler = value;
    }
    return FromEuler(euler, position);
}

void ReadRestPose(Reader& reader, Model& model, int bone, int parent,
    const std::vector<int>& actionKeys)
{
    for (std::size_t action = 0; action < actionKeys.size(); ++action)
    {
        const int keys = actionKeys[action];
        if (action != 0)
        {
            for (int i = 0; i < keys; ++i)
                (void)reader.Vec();
            for (int i = 0; i < keys; ++i)
                (void)reader.Vec();
            continue;
        }
        if (keys <= 0)
            continue;
        auto rest = ReadRestTrack(reader, keys);
        if (parent >= 0 && parent < bone)
            rest = Concat(model.rest[parent], rest);
        model.rest[bone] = rest;
    }
}

void ReadSkeleton(Reader& r, Model& result, const std::vector<int>& actions)
{
    const bool completeTracks=!actions.empty() &&
        std::all_of(actions.begin(),actions.end(),[](int keys){return keys>0;}) &&
        std::any_of(actions.begin(),actions.end(),[](int keys){return keys>=2;});
    std::array<View,maxBones> encodedTracks{};
    std::array<int,maxBones> parents{};
    for(int i=0;i<result.countBones;++i)
    {
        result.equivalent[i]=i;
        result.dummy[i]=r.U8()!=0;
        if(result.dummy[i]) continue;
        r.Take(32);
        const auto parent=r.S16();
        parents[i]=parent>=0 && parent<i ? parent : -1;
        const auto trackStart=r.at;
        ReadRestPose(r, result, i, parent, actions);
        encodedTracks[i]=r.data.subspan(trackStart,r.at-trackStart);
        if(completeTracks && !HasKnownBoneOverride(i))
        {
            // Equal local tracks at every stored key plus the same direct
            // parent prove equal rigid transforms, including interpolation.
            // Known code-driven overrides are not implied by track bytes.
            for(int prior=1;prior<i;++prior)
                if(!result.dummy[prior] && !HasKnownBoneOverride(prior) && parents[i]==parents[prior] &&
                   std::equal(encodedTracks[i].begin(),encodedTracks[i].end(),
                              encodedTracks[prior].begin(),encodedTracks[prior].end()))
                {
                    result.equivalent[i]=result.equivalent[prior];
                    break;
                }
        }
    }
}

Model Parse(View input)
{
    Model model;
    const auto payload = UnpackPayload(input, model);
    Reader reader{payload};
    constexpr auto modelNameSizeBytes = 32;
    reader.Take(modelNameSizeBytes);
    const auto meshCount = Check(reader.S16(), 50, "BMD mesh count exceeds engine limit");
    model.countBones = Check(reader.S16(), maxBones, "BMD bone count exceeds engine limit");
    const auto actionCount = Check(reader.S16(), 4096, "BMD action count exceeds engine limit");
    model.header = payload.first(reader.at);
    for (int mesh = 0; mesh < meshCount; ++mesh)
        model.meshes.push_back(ReadMesh(reader, meshCount));
    model.tail = payload.subspan(reader.at);
    const auto actionKeys = ReadActionKeyCounts(reader, actionCount);
    ReadSkeleton(reader, model, actionKeys);
    return model;
}

struct Edge
{
    int start;
    int end;
    bool operator<(const Edge& other) const
    {
        if (start != other.start)
            return start < other.start;
        return end < other.end;
    }
};
Edge EdgeKey(int a, int b)
{
    return {std::min(a, b), std::max(a, b)};
}

struct Box
{
    static constexpr auto inf=std::numeric_limits<double>::infinity();
    V lo{inf,inf,inf}, hi{-inf,-inf,-inf};
    void Add(V p)
    {
        for(int j=0;j<3;++j) { lo[j]=std::min(lo[j],p[j]); hi[j]=std::max(hi[j],p[j]); }
    }
    V Clamp(V p) const
    {
        for(int j=0;j<3;++j) p[j]=std::clamp(p[j],lo[j],hi[j]);
        return p;
    }
};

struct CellHash
{
    std::size_t operator()(const std::array<std::int64_t, 3>& cell) const noexcept
    {
        constexpr std::uint64_t fnvOffsetBasis = 14695981039346656037ULL;
        constexpr std::uint64_t fnvPrime = 1099511628211ULL;
        std::uint64_t hash = fnvOffsetBasis;
        for (const auto coord : cell)
        {
            hash ^= static_cast<std::uint64_t>(coord);
            hash *= fnvPrime;
        }
        hash ^= hash >> 33;
        return static_cast<std::size_t>(hash);
    }
};

std::vector<int> Topology(const std::vector<V>& p)
{
    using Cell=std::array<std::int64_t,3>;
    std::unordered_map<Cell,std::vector<int>,CellHash> cells;
    cells.reserve(p.size());
    std::vector<int> representative;
    representative.reserve(p.size());
    for(std::size_t k=0;k<p.size();++k)
    {
        Cell cell{};
        bool grid=true;
        for(int j=0;j<3;++j)
        {
            const auto v=std::floor(p[k][j]/weldTolerance);
            if(std::abs(v)>1.e15) { grid=false; break; }
            cell[j]=static_cast<std::int64_t>(v);
        }
        int first=static_cast<int>(k);
        if(grid)
        {
            for(int a=-1;a<=1;++a) for(int b=-1;b<=1;++b) for(int c=-1;c<=1;++c)
            {
                const auto it=cells.find({cell[0]+a,cell[1]+b,cell[2]+c});
                if(it==cells.end()) continue;
                for(const auto i:it->second)
                    if(Length(p[k]-p[i])<=weldTolerance) first=std::min(first,i);
            }
            if(first==static_cast<int>(k)) cells[cell].push_back(first);
        }
        representative.push_back(first);
    }
    return representative;
}

struct Incident { int face,start,end; };
struct Shared
{
    // Stored in vertex-index order; each half-edge references the one common
    // curve and one common set of samples. No half-edge can split on its own.
    int start{}, end{}, startBone{}, endBone{};
    bool splitUV{};
    V n0{}, n1{};
    std::array<std::optional<Corner>, 3> points{};
};
struct Triangle
{
    std::array<Corner,3> c{};
    View raw; // retained byte-for-byte if unmodified
    V area{};
    bool eligible{};
};
std::vector<Triangle> Triangulate(const Mesh& m, const std::vector<V>& pos, const Model& palette,
    bool allowAliases, bool lock, bool& usable)
{
    std::vector<Triangle> result;
    for(const auto& f:m.faces)
    {
        if(lock && f.size!=3) { usable=false; return {}; }
        result.push_back({{f.corn[0],f.corn[1],f.corn[2]},f.size==3?f.raw:View{}});
        if(f.size==4) result.push_back({{f.corn[0],f.corn[2],f.corn[3]},{}});
    }
    for(auto& tri:result)
    {
        const auto &a=tri.c[0], &b=tri.c[1], &c=tri.c[2];
        tri.area=Cross(pos[b.v]-pos[a.v],pos[c.v]-pos[a.v]);
        if(Length(tri.area)==0) { usable=false; return {}; }
        const auto bone=m.vertices[a.v].bone;
        // Distinct bone indices may be refined only when complete stored
        // tracks prove identical rigid motion. Arbitrarily articulated
        // parents and all of their shared boundaries stay unmodified.
        auto group=[&](int id){return allowAliases?palette.equivalent[id]:id;};
        tri.eligible=!lock && std::all_of(tri.c.begin(),tri.c.end(),[&](const auto& k) {
            const auto id=m.vertices[k.v].bone;
            return group(id)==group(bone) && m.normals[k.n].bone==id && Length(m.normals[k.n].n)>1.e-8;
        });
    }
    return result;
}
using Bary = std::array<double,3>;
int DominantBone(const Mesh& m,const Triangle& tri,Bary b)
{
    constexpr double tie=1.e-5;
    const auto best=*std::max_element(b.begin(),b.end());
    int chosen=std::numeric_limits<int>::max();
    for(int i=0;i<3;++i)
        if(best-b[i]<tie) chosen=std::min(chosen,m.vertices[tri.c[i].v].bone);
    return chosen;
}

struct Patch
{
    std::array<V,3> p{}, normal{}, along{}, back{}, quadratic{}, edgeN0{}, edgeN1{};
    std::array<bool,3> rounded{};
    V center{};
    static V Control(V a,V b,V n,double alpha)
    {
        return (a*2.+b-n*(alpha*Dot(b-a,n)))*(1./3.);
    }
    static V QuadraticControl(V a,V b,V n,V m)
    {
        // Vlachos et al., Curved PN Triangles, I3D 2001, section 3.3:
        // reflect the sum across the plane perpendicular to the edge.
        const auto edge=b-a;
        const auto denom=Dot(edge,edge);
        return Unit(denom>0. ? n+m-edge*(2.*Dot(edge,n+m)/denom) : n+m);
    }
    void Prepare()
    {
        V sum{}, centroid{};
        for(int i=0;i<3;++i)
        {
            const int j=(i+1)%3;
            const auto n=rounded[i]?edgeN0[i]:normal[i];
            const auto m=rounded[i]?edgeN1[i]:normal[j];
            along[i]=Control(p[i],p[j],n,rounded[i]?soft:0.);
            back[i]=Control(p[j],p[i],m,rounded[i]?soft:0.);
            quadratic[i]=QuadraticControl(p[i],p[j],n,m);
            sum=sum+along[i]+back[i];
            centroid=centroid+p[i];
        }
        const auto e=sum*(1./6.);
        center=e+(e-centroid*(1./3.))*.5;
    }
    V Linear(Bary b) const
    {
        return p[0]*b[0]+p[1]*b[1]+p[2]*b[2];
    }
    V Position(Bary b) const
    {
        auto v=center*(6.*b[0]*b[1]*b[2]);
        for(int i=0;i<3;++i)
        {
            const auto w=b[i],u=b[(i+1)%3];
            v=v+p[i]*(w*w*w)+along[i]*(3.*w*w*u)+back[i]*(3.*w*u*u);
        }
        return v;
    }
    V NormalAt(Bary b) const
    {
        V n{};
        for(int i=0;i<3;++i) n=n+normal[i]*(b[i]*b[i])+quadratic[i]*(b[i]*b[(i+1)%3]);
        return Unit(n);
    }
};
struct OutputMesh
{
    const Mesh* original{};
    std::vector<Vertex> vertices;
    std::vector<Normal> normals;
    std::vector<UV> uv;
    std::vector<Triangle> faces;
};
int VertexCount(const OutputMesh& m) { return static_cast<int>(m.original->vertices.size()+m.vertices.size()); }
int NormalCount(const OutputMesh& m) { return static_cast<int>(m.original->normals.size()+m.normals.size()); }
int UVCount(const OutputMesh& m) { return static_cast<int>(m.original->uv.size()+m.uv.size()); }
int FaceCount(const OutputMesh& m) { return static_cast<int>(m.faces.size()); }

std::map<Edge, Shared> FindSmoothEdges(const Mesh& m, const Model& skeleton,
    const std::vector<Triangle>& triangles, const std::vector<V>& position, const std::vector<V>& normals,
    const std::vector<int>& welded, bool allowAliases)
{
    std::map<Edge,std::vector<Incident>> topology;
    for(int face=0;face<static_cast<int>(triangles.size());++face)
        for(int j=0;j<3;++j)
        {
            auto& t=triangles[face];
            const auto a=t.c[j].v, b=t.c[(j+1)%3].v;
            topology[EdgeKey(welded[a],welded[b])].push_back({face,j,(j+1)%3});
        }
    std::map<Edge,Shared> shared;
    for(const auto& [edge,pair]:topology)
    {
        if(edge.start==edge.end || pair.size()!=2) continue;
        const auto [fi,i,j]=pair[0];
        const auto [fj,k,l]=pair[1];
        const auto& t=triangles[fi]; const auto& u=triangles[fj];
        if(!t.eligible || !u.eligible || Dot(Unit(t.area),Unit(u.area))<creaseCos) continue;
        const auto a=t.c[i], b=t.c[j], c=u.c[l], d=u.c[k];
        const auto equalPoint=[&](int v,int w)
        {
            // Spatial neighborhood identifies connectivity; rounding a pair
            // with an existing geometric gap would instead hide the gap at one
            // sample but open the others. True UV splits have equal endpoints.
            const auto delta=position[v]-position[w];
            return delta.x==0. && delta.y==0. && delta.z==0.;
        };
        auto group=[&](int id){return allowAliases?skeleton.equivalent[id]:id;};
        const auto aBone=m.vertices[a.v].bone, bBone=m.vertices[b.v].bone;
        const auto cBone=m.vertices[c.v].bone, dBone=m.vertices[d.v].bone;
        if(welded[a.v]!=welded[c.v] || welded[b.v]!=welded[d.v] ||
           !equalPoint(a.v,c.v) || !equalPoint(b.v,d.v) || group(aBone)!=group(cBone) || group(bBone)!=group(dBone))
            continue;
        if(Dot(normals[a.n],normals[c.n])<creaseCos || Dot(normals[b.n],normals[d.n])<creaseCos) continue;
        Shared e; e.start=welded[a.v]; e.end=welded[b.v];
        e.startBone=std::min(aBone,cBone); e.endBone=std::min(bBone,dBone);
        e.splitUV=m.uv[a.u]!=m.uv[c.u] || m.uv[b.u]!=m.uv[d.u];
        e.n0=Unit(normals[a.n]+normals[c.n]); e.n1=Unit(normals[b.n]+normals[d.n]);
        if(e.start>e.end)
        {
            std::swap(e.start,e.end); std::swap(e.startBone,e.endBone); std::swap(e.n0,e.n1);
        }
        shared.emplace(edge,e);
    }
    return shared;
}

using SubTriangles = std::vector<std::array<Corner, 3>>;

struct PatchSource
{
    const Mesh& mesh;
    const Model& skeleton;
    const std::vector<V>& positions;
    const std::vector<V>& normals;
    const std::array<Box, maxBones>& localBounds;
    const std::vector<int>& welded;
    double globalEnvelope;
};

struct TriangleSubdivision
{
    const PatchSource& source;
    const Triangle& triangle;
    OutputMesh& output;
    int degree;
    Patch patch;
    std::array<Shared*, 3> edges{};
    bool sampleUnsafe = false;

    int LoadEdges(std::map<Edge, Shared>& shared)
    {
        for (int corner = 0; corner < 3; ++corner)
        {
            const auto current = triangle.c[corner];
            const auto next = triangle.c[(corner + 1) % 3];
            patch.p[corner] = source.positions[current.v];
            patch.normal[corner] = source.normals[current.n];
            const auto key = EdgeKey(source.welded[current.v], source.welded[next.v]);
            const auto entry = shared.find(key);
            if (entry == shared.end())
                continue;
            auto& edge = entry->second;
            patch.rounded[corner] = true;
            edges[corner] = &edge;
            const bool forward = source.welded[current.v] == edge.start;
            patch.edgeN0[corner] = forward ? edge.n0 : edge.n1;
            patch.edgeN1[corner] = forward ? edge.n1 : edge.n0;
        }
        return static_cast<int>(std::count(patch.rounded.begin(), patch.rounded.end(), true));
    }

    UV TextureAt(Bary bary) const
    {
        UV uv{};
        for (int corner = 0; corner < 3; ++corner)
        {
            const auto& sourceUv = source.mesh.uv[triangle.c[corner].u];
            for (int axis = 0; axis < 2; ++axis)
                uv[axis] += sourceUv[axis] * bary[corner];
        }
        return uv;
    }

    Corner AddSample(Bary bary, V point, V base, V normal, double span,
        std::optional<int> forcedBone = std::nullopt)
    {
        constexpr double maxLocalDisplacementRatio = .060;
        constexpr double roundTripFloatTolerance = 1.e-6;
        constexpr double minimumUnitNormalLength = .99;
        const auto bone = forcedBone ? *forcedBone : DominantBone(source.mesh, triangle, bary);
        const auto& transform = source.skeleton.rest[bone];
        auto delta = point - base;
        const auto limit = std::min(source.globalEnvelope, span * maxLocalDisplacementRatio);
        const auto displacement = Length(delta);
        if (displacement > limit)
            delta = delta * (limit / displacement);

        // Rigid motion preserves this displacement bound. Compare the exact
        // rounded coordinates that will be stored in the emitted BMD.
        const auto baseLocal = transform.InversePoint(base);
        const auto movedLocal = transform.InversePoint(base + delta);
        const auto local = ToF32(source.localBounds[bone].Clamp(movedLocal));
        const auto roundingTolerance = std::max(1., Length(baseLocal)) * roundTripFloatTolerance;
        if (Length(local - baseLocal) > limit + roundingTolerance)
            sampleUnsafe = true;

        const auto localNormal = ToF32(Unit(transform.InverseNormal(normal)));
        Require(Length(localNormal) > minimumUnitNormalLength, "invalid PN normal");
        Corner corner{VertexCount(output), NormalCount(output), UVCount(output)};
        output.vertices.push_back({bone, local});
        output.normals.push_back({bone, localNormal, corner.v});
        output.uv.push_back(TextureAt(bary));
        return corner;
    }

    Corner SampleEdge(int corner, int step)
    {
        constexpr double midpointTolerance = 1.e-5;
        const auto next = (corner + 1) % 3;
        auto& edge = *edges[corner];
        const bool forward = source.welded[triangle.c[corner].v] == edge.start;
        const auto index = forward ? step : degree - step;
        Bary bary{};
        bary[next] = static_cast<double>(step) / degree;
        bary[corner] = 1. - bary[next];

        auto& existingPoint = edge.points[index];
        if (!existingPoint)
        {
            const auto startWeight = bary[corner];
            const auto endWeight = bary[next];
            const auto normal = Unit(patch.edgeN0[corner] * (startWeight * startWeight)
                + patch.edgeN1[corner] * (endWeight * endWeight)
                + patch.quadratic[corner] * (startWeight * endWeight));
            const auto t = static_cast<double>(index) / degree;
            int bone = t < .5 ? edge.startBone : edge.endBone;
            if (std::abs(1. - 2. * t) < midpointTolerance)
                bone = std::min(edge.startBone, edge.endBone);

            const auto curved = patch.Position(bary);
            const auto linear = patch.Linear(bary);
            const auto span = Length(patch.p[next] - patch.p[corner]);
            existingPoint = AddSample(bary, curved, linear, normal, span, bone);
            return *existingPoint;
        }
        auto result = *existingPoint;
        if (edge.splitUV)
        {
            result.u = UVCount(output);
            output.uv.push_back(TextureAt(bary));
        }
        return result;
    }

    SubTriangles CubicParts(int edgeCount)
    {
        std::vector<Corner> boundary;
        for (int corner = 0; corner < 3; ++corner)
        {
            boundary.push_back(triangle.c[corner]);
            if (!edges[corner])
                continue;
            boundary.push_back(SampleEdge(corner, 1));
            boundary.push_back(SampleEdge(corner, 2));
        }

        constexpr Bary center{1. / 3., 1. / 3., 1. / 3.};
        const auto span = std::min({Length(patch.p[0] - patch.p[1]), Length(patch.p[1] - patch.p[2]),
                                    Length(patch.p[2] - patch.p[0])});
        const auto curved = patch.Position(center);
        const auto linear = patch.Linear(center);
        const auto normal = patch.NormalAt(center);
        const auto x = AddSample(center, curved, linear, normal, span);
        if (edgeCount == 3)
        {
            // Uniform order-three barycentric lattice, with every boundary edge split.
            const auto& b = boundary;
            return {{b[0], b[1], b[8]}, {b[1], b[2], x}, {b[1], x, b[8]},
                    {b[2], b[3], b[4]}, {b[2], b[4], x}, {x, b[4], b[5]},
                    {x, b[5], b[7]}, {x, b[7], b[8]}, {b[5], b[6], b[7]}};
        }

        // A fan leaves each locked edge as one exact original segment.
        SubTriangles parts;
        for (std::size_t i = 0; i < boundary.size(); ++i)
            parts.push_back({boundary[i], boundary[(i + 1) % boundary.size()], x});
        return parts;
    }

    SubTriangles QuadraticParts(int edgeCount)
    {
        std::array<Corner, 3> mid{};
        for (int corner = 0; corner < 3; ++corner)
        {
            if (edges[corner])
                mid[corner] = SampleEdge(corner, 1);
        }
        const auto& c = triangle.c;
        if (edgeCount == 3)
            return {{c[0], mid[0], mid[2]}, {mid[0], c[1], mid[1]}, {mid[2], mid[1], c[2]},
                    {mid[0], mid[1], mid[2]}};
        if (edgeCount == 1)
        {
            const auto rounded = std::find(patch.rounded.begin(), patch.rounded.end(), true);
            const auto i = static_cast<int>(rounded - patch.rounded.begin());
            return {{c[i], mid[i], c[(i + 2) % 3]}, {mid[i], c[(i + 1) % 3], c[(i + 2) % 3]}};
        }

        const auto locked = std::find(patch.rounded.begin(), patch.rounded.end(), false);
        const auto lockedEdge = static_cast<int>(locked - patch.rounded.begin());
        const auto next = (lockedEdge + 1) % 3;
        const auto last = (lockedEdge + 2) % 3;
        return {{c[lockedEdge], c[next], mid[last]}, {c[next], mid[next], mid[last]},
                {mid[last], mid[next], c[last]}};
    }

    V RestPosition(int index) const
    {
        if (index < static_cast<int>(source.positions.size()))
            return source.positions[index];
        const auto& vertex = output.vertices[index - source.positions.size()];
        return source.skeleton.rest[vertex.bone].Point(vertex.p);
    }

    bool Append(int edgeCount)
    {
        patch.Prepare();
        const auto parts = degree == 3 ? CubicParts(edgeCount) : QuadraticParts(edgeCount);
        if (sampleUnsafe)
            return false;

        constexpr double minSignedAreaRatio = .015;
        for (const auto& part : parts)
        {
            const auto start = RestPosition(part[0].v);
            const auto second = RestPosition(part[1].v);
            const auto third = RestPosition(part[2].v);
            const auto area = Cross(second - start, third - start);
            if (Dot(triangle.area, area) <= minSignedAreaRatio * Dot(triangle.area, triangle.area))
                return false;
            output.faces.push_back({{part[0], part[1], part[2]}, {}});
        }
        return true;
    }
};

std::optional<OutputMesh> MakeMesh(const Mesh& mesh, const Model& skeleton,
    bool allowAliases, bool lock, int degree, int triangleLimit)
{
    std::vector<V> positions;
    std::vector<V> normals;
    std::array<Box, maxBones> localBounds{};
    Box restBounds;
    for (const auto& vertex : mesh.vertices)
    {
        const auto moved = skeleton.rest[vertex.bone].Point(vertex.p);
        positions.push_back(moved);
        localBounds[vertex.bone].Add(vertex.p);
        restBounds.Add(moved);
    }
    for (const auto& normal : mesh.normals)
        normals.push_back(Unit(skeleton.rest[normal.bone].Normal(normal.n)));

    OutputMesh output;
    output.original = &mesh;
    bool usable = true;
    const auto triangles = Triangulate(mesh, positions, skeleton, allowAliases, lock, usable);
    if (!usable || static_cast<int>(triangles.size()) > triangleLimit)
        return std::nullopt;
    if (triangles.empty() || lock || degree == 1)
    {
        output.faces = triangles;
        return output;
    }
    const auto welded = Topology(positions);
    auto shared = FindSmoothEdges(mesh, skeleton, triangles, positions, normals, welded, allowAliases);
    constexpr double globalDisplacementRatio = .014;
    const auto globalEnvelope = Length(restBounds.hi - restBounds.lo) * globalDisplacementRatio;
    const PatchSource source{mesh, skeleton, positions, normals, localBounds, welded, globalEnvelope};

    for (const auto& triangle : triangles)
    {
        if (!triangle.eligible)
        {
            output.faces.push_back(triangle);
            continue;
        }

        TriangleSubdivision subdivision{source, triangle, output, degree, {}};
        const int edgeCount = subdivision.LoadEdges(shared);
        if (degree == 2 && edgeCount == 0)
        {
            output.faces.push_back(triangle);
            continue;
        }
        if (!subdivision.Append(edgeCount) || VertexCount(output) > vertexBudget ||
            NormalCount(output) > normalBudget || UVCount(output) > uvBudget || FaceCount(output) > triangleLimit)
            return std::nullopt;
    }
    // Unchanged triangles are not checked mid-iteration.
    if (FaceCount(output) > triangleLimit)
        return std::nullopt;
    return output;
}

void EncodeMesh(Bytes& payload,const OutputMesh& out)
{
    const auto& m=*out.original;
    U16(payload,VertexCount(out)); U16(payload,NormalCount(out)); U16(payload,UVCount(out));
    U16(payload,FaceCount(out)); U16(payload,m.texture);
    Append(payload,m.baseVertices);
    for(const auto& v:out.vertices) { U16(payload,v.bone); U16(payload,0); Vec(payload,v.p); }
    Append(payload,m.baseNormals);
    for(const auto& n:out.normals)
    {
        U16(payload,n.bone); U16(payload,0); Vec(payload,n.n); U16(payload,n.bind); U16(payload,0);
    }
    Append(payload,m.baseUVs);
    for(const auto& u:out.uv) { F32(payload,u[0]); F32(payload,u[1]); }
    for(const auto& f:out.faces)
    {
        if(!f.raw.empty()) { Append(payload,f.raw); continue; }
        payload.push_back(3); payload.push_back(0);
        for(int i=0;i<3;++i)
        {
            for (const auto& corner : f.c)
            {
                int index = corner.u;
                if (i == 0)
                    index = corner.v;
                else if (i == 1)
                    index = corner.n;
                U16(payload, index);
            }
            U16(payload,0);
        }
        payload.insert(payload.end(),38,0);
    }
    Append(payload,m.textureName);
}

std::pair<std::string,std::string> CategoryAndStem(std::string_view path)
{
    std::string lower(path);
    for(auto& c:lower) c=c=='\\'?'/':static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const auto last=lower.find_last_of('/');
    auto stem=last==std::string::npos ? lower : lower.substr(last+1);
    if(stem.ends_with(".bmd")) stem.resize(stem.size()-4);
    std::string cat;
    if(last!=std::string::npos && last!=0)
    {
        const auto parent=lower.find_last_of('/',last-1);
        cat=parent==std::string::npos ? lower.substr(0,last) : lower.substr(parent+1,last-parent-1);
    }
    return {cat,stem};
}
bool IsArmor(std::string_view stem)
{
    for (std::string_view prefix : {"cw_", "hdk_", "t_"})
    {
        if (!stem.starts_with(prefix))
            continue;
        stem.remove_prefix(prefix.size());
        break;
    }
    for(const auto p:{"helm","armor","pant","glove","boot","maskhelmmale","hair","face","robe"})
        if(stem.starts_with(p)) return true;
    return false;
}
bool HasHiddenTextureScript(View rawName)
{
    std::string_view s(reinterpret_cast<const char*>(rawName.data()), rawName.size());
    const auto end = s.find('\0');
    if (end != std::string_view::npos) s = s.substr(0, end);
    const auto under = s.find('_');
    if (under == std::string_view::npos) return false;
    const auto dot = s.find('.', under);
    const auto flags = s.substr(under + 1, (dot == std::string_view::npos ? s.size() : dot) - (under + 1));
    if (flags.empty() || flags.size() > 4) return false;
    bool hasH = false;
    for (char c : flags)
    {
        if (c != 'R' && c != 'H' && c != 'S' && c != 'N') return false;
        if (c == 'H') hasH = true;
    }
    return hasH;
}
bool IsProcedural(std::string_view cat,std::string_view stem,int idx,View textureName)
{
    if (HasHiddenTextureScript(textureName)) return true;
    if(cat=="monster")
        return (stem=="monster52"&&idx==1)||(stem=="monster63"&&idx==2)||
            (stem=="monster70"&&(idx==2||idx==4));
    return cat=="player"&&((stem=="pantmale19"&&idx==2)||(stem=="pantmale20"&&idx==3)||(stem=="pantmale23"&&idx==2));
}

void VerifyOutputFraming(View result, View payload, const Model& model)
{
    constexpr std::size_t bmdHeaderBytes = 4;
    constexpr std::size_t encryptedHeaderBytes = 8;
    constexpr int plainVersion = 0x0a;
    constexpr int encryptedVersion = 0x0c;

    Require(result.size() >= bmdHeaderBytes && result.size() <= maxBytes,
            "remastered BMD exceeds engine file limit");
    Require(result[0] == 'B' && result[1] == 'M' && result[2] == 'D' &&
                result[3] == static_cast<Byte>(model.version),
            "generated BMD header or version mismatch");
    Require(payload.size() >= model.header.size() + model.tail.size(),
            "generated BMD payload truncated");
    const auto payloadTail = payload.last(model.tail.size());
    Require(std::equal(model.tail.begin(), model.tail.end(), payloadTail.begin(), payloadTail.end()),
            "generated BMD payload failed tail preservation");

    if (model.version == encryptedVersion)
    {
        Require(result.size() >= encryptedHeaderBytes, "truncated encrypted BMD length header");
        const auto encodedLength = Reader::U32At(result.subspan(bmdHeaderBytes, bmdHeaderBytes));
        Require(encodedLength == payload.size() && encodedLength > 0 &&
                    result.size() == encryptedHeaderBytes + payload.size() + model.trailer.size(),
                "generated encrypted BMD framing length mismatch");
        const auto resultTrailer = result.subspan(encryptedHeaderBytes + payload.size());
        Require(std::equal(model.trailer.begin(), model.trailer.end(),
                           resultTrailer.begin(), resultTrailer.end()),
                "generated encrypted BMD trailer mismatch");
    }
    else
    {
        Require(model.version == plainVersion && result.size() == bmdHeaderBytes + payload.size(),
                "generated plaintext BMD framing length mismatch");
        const auto resultTail = result.last(model.tail.size());
        Require(std::equal(model.tail.begin(), model.tail.end(), resultTail.begin(), resultTail.end()),
                "generated plaintext BMD failed tail preservation");
    }

#ifndef NDEBUG
    // Debug builds retain a full decode round-trip against the wire parser.
    const auto check = Parse(result);
    Require(check.meshes.size() == model.meshes.size() &&
                std::equal(model.tail.begin(), model.tail.end(), check.tail.begin(), check.tail.end()),
            "generated BMD data failed skeleton/slot round-trip");
#endif
}

Bytes Transform(View source,std::string_view relative,View requestedSkeleton)
{
    auto model=Parse(source);
    const auto [category,stem]=CategoryAndStem(relative);
    bool external=category=="player"&&IsArmor(stem);
    auto needs=[&](const auto& v){return v.bone>=model.countBones;};
    for(const auto& m:model.meshes)
        external=external||std::any_of(m.vertices.begin(),m.vertices.end(),needs)||
                           std::any_of(m.normals.begin(),m.normals.end(),needs);
    std::optional<Model> player;
    if(external)
    {
        Require(!requestedSkeleton.empty(),"BMD requires original Player palette");
        player=Parse(requestedSkeleton);
    }
    const auto& palette=player?*player:model;
    int before=0;
    std::vector<int> meshBefore;
    for(const auto& m:model.meshes)
    {
        for (const auto& vertex : m.vertices)
        {
            const bool active = vertex.bone < palette.countBones && !palette.dummy[vertex.bone];
            Require(active, "invalid active BMD vertex bone");
        }
        for (const auto& normal : m.normals)
        {
            const bool active = normal.bone < palette.countBones && !palette.dummy[normal.bone];
            Require(active, "invalid active BMD normal bone");
        }
        int count=0;
        for(const auto& f:m.faces) count+=f.size-2;
        before+=count; meshBefore.push_back(count);
    }
    // Player equipment can inherit externally generated posing/attachments;
    // equivalence of authored tracks alone is not proof for an external rig.
    const bool allowAliases=!external && (category=="monster" || category=="npc");
    int budget=std::max(0,triangleBudget-before);
    Bytes payload; Append(payload,model.header);
    bool changed=false;
    for(std::size_t i=0;i<model.meshes.size();++i)
    {
        const auto& mesh=model.meshes[i];
        const auto lock=IsProcedural(category,stem,static_cast<int>(i),mesh.textureName);
        // Charge only actual added faces to the shared whole-model budget.
        // An original mesh already above the budget may not grow further.
        const auto perMesh=std::min(32'767,meshBefore[i]+budget);
        std::optional<OutputMesh> out;
        if(mesh.vertices.size()<=vertexBudget && mesh.normals.size()<=normalBudget && !lock && budget>0)
            for(int d:{3,2})
                if((out=MakeMesh(mesh,palette,allowAliases,false,d,perMesh))) break;
        if(!out) out=MakeMesh(mesh,palette,allowAliases,lock,1,perMesh);
        if(!out) Fail("degenerate or oversized original BMD; preserve original");
        changed=changed||!out->vertices.empty()||out->faces.size()!=mesh.faces.size();
        const auto delta=FaceCount(*out)-meshBefore[i];
        budget-=std::max(0,delta);
        EncodeMesh(payload,*out);
    }
    if(!changed) return Bytes(source.begin(),source.end());
    Append(payload,model.tail);
    Bytes result{'B','M','D',static_cast<Byte>(model.version)};
    if(model.version==0x0c)
    {
        Require(payload.size()<=static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()),
                "remastered encrypted BMD exceeds int32 length");
        U32(result,static_cast<std::uint32_t>(payload.size()));
        Append(result,MapCrypt(payload,true));
        Append(result,model.trailer);
    }
    else
        Append(result,payload);
    VerifyOutputFraming(result, payload, model);
    return result;
}
}

bool RemasterBmd(std::span<const std::uint8_t> source, std::string_view relative,
                 std::span<const std::uint8_t> playerSkeleton,
                 std::vector<std::uint8_t>& output, std::string& error)
{
    try
    {
        auto result=Transform(source,relative,playerSkeleton);
        output=std::move(result);
        error.clear();
        return true;
    }
    catch(const std::exception& exc)
    {
        error=exc.what();
        return false;
    }
}
}
