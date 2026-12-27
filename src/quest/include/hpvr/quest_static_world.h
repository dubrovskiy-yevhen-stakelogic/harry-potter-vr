#pragma once
// Static world cache: the opaque world triangles of a level, prepared once at load and drawn from
// their own vertex and index buffer.
//  * vertices that are equal byte for byte are stored once (positions stay floats: other passes
//    compare depths that must be equal bit for bit);
//  * triangles are sorted by surface class, then by 8 m cell (a cluster), so each class is drawn by the
//    smallest shader that covers it and neighbouring clusters join into one draw;
//  * back faces are culled, two-sided triangles are stored with both windings. The backs of all others
//    are not lost: single pixels of them show through the cracks between faces that share only a part
//    of an edge, whole patches through the holes of masked faces. They are clusters of their own, drawn
//    after everything that hides them;
//  * faces the old draw settled by draw order (two faces in one plane) keep that order in `ordered`,
//    a short list drawn first and with the full shader. The depth test is LESS: at equal depth the
//    first face drawn stays.
// The cooked vertices are the input and stay as they are. Pure; tested in quest_static_world_tests.cpp.
#include "hpvr/quest_perf_budget.h"
#include "hpvr/quest_surface_pass.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace hpvr::quest::static_world {

// plain: light map, nothing else. masked: plus the alpha test. special: every other opaque style.
// wood: the reflecting floors.
// plain_back, wood_back: the same triangles turned over.
enum Class : unsigned { kPlain, kMasked, kSpecial, kWood, kPlainBack, kWoodBack, kClasses, kSky, kHidden };

inline constexpr std::uint32_t kMaskedFlag=0x00000002U,kWoodFlag=0x10000000U;
inline constexpr std::uint32_t kSpecialFlags=surface_pass::kRawTexel|surface_pass::kWet|surface_pass::kFlipbook|
    surface_pass::kAutoPan|surface_pass::kTranslucent|0x60000000U;  // 0x4...: UI, 0x2...: ghost tint

// Flags as uploaded (PatchSurfaceVertices): hidden faces already carry kInvisible.
[[nodiscard]] constexpr Class ClassOf(std::uint32_t flags,bool has_lightmap){
    if(flags&surface_pass::kInvisible)return kHidden;
    if(flags&surface_pass::kSky)return kSky;
    if((flags&kSpecialFlags)||!has_lightmap||((flags&kMaskedFlag)&&(flags&kWoodFlag)))return kSpecial;
    if(flags&kMaskedFlag)return kMasked;
    return flags&kWoodFlag?kWood:kPlain;
}

struct Options {
    float cell_m=8;
    std::uint32_t max_triangles=512;
    // Draw order of the path this cache replaces: cooked order, or cell by cell (perf::BuildWorldClusters).
    bool cell_order=false;
    float tie_m=.003F;              // faces closer than this can meet at equal depth
    float bounds_margin_m=.01F;     // rounding of the frustum planes
};

template<class Vertex>
struct World {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::array<std::vector<perf::WorldChunk>,kClasses> clusters;
    perf::DrawRange ordered,sky;  // sky: eye-relative, never culled, cooked order
    std::size_t source_triangles=0,two_sided=0,ordered_wood=0;
    [[nodiscard]] bool empty() const{return indices.empty();}
    [[nodiscard]] std::size_t cluster_count() const{
        std::size_t n=0;for(const auto& c:clusters)n+=c.size();return n;}
};

namespace detail {
using Vec3d=std::array<double,3>;
inline Vec3d Sub(const Vec3d& a,const Vec3d& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
inline double Dot(const Vec3d& a,const Vec3d& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Vec3d Cross(const Vec3d& a,const Vec3d& b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}

struct Face {
    std::array<Vec3d,3> p{};
    Vec3d normal{};double d=0;
    perf::Bounds box;
    std::uint32_t source=0;      // first cooked vertex
    std::uint64_t cell=0;
    Class surface=kHidden;
    std::uint32_t cluster=0;     // unique over all classes
    bool two_sided=false;
};

// Do both faces lie in one plane where they cover each other?
inline bool SamePlaneOverlap(const Face& a,const Face& b,double tie){
    if(std::abs(Dot(a.normal,b.normal))<.9995)return false;
    // Clip a against the three edge planes of b, then look at the gap over what is left.
    std::array<Vec3d,9> polygon{a.p[0],a.p[1],a.p[2]},next{};
    std::size_t count=3;
    for(unsigned edge=0;edge<3;++edge){
        const auto& from=b.p[edge];
        const auto inward=Cross(b.normal,Sub(b.p[(edge+1)%3],from));
        const double length=std::sqrt(Dot(inward,inward));
        if(!(length>0))return false;
        std::size_t kept=0;
        for(std::size_t i=0;i<count;++i){
            const auto& p=polygon[i];const auto& q=polygon[(i+1)%count];
            // Neighbours that share an edge are not an overlap.
            const double dp=Dot(inward,Sub(p,from))/length-1e-4,dq=Dot(inward,Sub(q,from))/length-1e-4;
            if(dp>=0)next[kept++]=p;
            if((dp>=0)!=(dq>=0)){
                const double t=dp/(dp-dq);
                next[kept++]={p[0]+(q[0]-p[0])*t,p[1]+(q[1]-p[1])*t,p[2]+(q[2]-p[2])*t};
            }
        }
        polygon=next;count=kept;
        if(count<3)return false;
    }
    double low=1e30,high=-1e30;Vec3d area{};
    for(std::size_t i=0;i<count;++i){
        const double gap=Dot(b.normal,polygon[i])-b.d;
        low=std::min(low,gap);high=std::max(high,gap);
        if(i>1){const auto c=Cross(Sub(polygon[i-1],polygon[0]),Sub(polygon[i],polygon[0]));for(unsigned k=0;k<3;++k)area[k]+=c[k];}
    }
    return low<=tie&&high>=-tie&&Dot(area,area)>4e-12;
}

inline std::uint32_t Root(std::vector<std::uint32_t>& parent,std::uint32_t i){
    while(parent[i]!=i){parent[i]=parent[parent[i]];i=parent[i];}
    return i;
}

// Marks every face whose old winner the new order could change, with all faces in its plane.
inline std::vector<char> OrderedFaces(const std::vector<Face>& faces,double tie){
    std::vector<std::uint32_t> parent(faces.size());std::iota(parent.begin(),parent.end(),0U);
    std::vector<char> conflict(faces.size(),0);
    constexpr float kCell=4;
    const auto coordinate=[](float v){return static_cast<std::int32_t>(std::clamp(std::floor(v/kCell),-1e6F,1e6F));};
    const auto key=[](std::int32_t x,std::int32_t y,std::int32_t z){
        return std::uint64_t(x+(1<<20))<<42U|std::uint64_t(y+(1<<20))<<21U|std::uint64_t(z+(1<<20));};
    std::vector<std::pair<std::uint64_t,std::uint32_t>> entries;entries.reserve(faces.size()*3);
    const float pad=static_cast<float>(tie);
    for(std::uint32_t f=0;f<faces.size();++f){
        std::array<std::int32_t,3> lo{},hi{};
        for(unsigned a=0;a<3;++a){lo[a]=coordinate(faces[f].box.minimum[a]-pad);hi[a]=coordinate(faces[f].box.maximum[a]+pad);}
        for(auto x=lo[0];x<=hi[0];++x)for(auto y=lo[1];y<=hi[1];++y)for(auto z=lo[2];z<=hi[2];++z)
            entries.push_back({key(x,y,z),f});
    }
    std::ranges::sort(entries);
    for(std::size_t begin=0;begin<entries.size();){
        std::size_t end=begin;while(end<entries.size()&&entries[end].first==entries[begin].first)++end;
        for(auto i=begin;i<end;++i)for(auto j=i+1;j<end;++j){
            const auto& a=faces[entries[i].second];const auto& b=faces[entries[j].second];
            std::array<std::int32_t,3> corner{};bool apart=false;
            for(unsigned k=0;k<3&&!apart;++k){
                const float lo=std::max(a.box.minimum[k],b.box.minimum[k])-pad;
                apart=lo>std::min(a.box.maximum[k],b.box.maximum[k])+pad;
                corner[k]=coordinate(lo);
            }
            // A pair shares several cells: only the one with the lowest common corner looks at it.
            if(apart||key(corner[0],corner[1],corner[2])!=entries[i].first||!SamePlaneOverlap(a,b,tie))continue;
            const auto ra=Root(parent,entries[i].second),rb=Root(parent,entries[j].second);
            const bool moved=a.cluster!=b.cluster||Dot(a.normal,b.normal)<0||a.two_sided!=b.two_sided;
            conflict[ra]=char(conflict[ra]||conflict[rb]||moved);
            parent[rb]=ra;
        }
        begin=end;
    }
    std::vector<char> out(faces.size(),0);
    for(std::uint32_t f=0;f<faces.size();++f)out[f]=conflict[Root(parent,f)];
    return out;
}

// Stores equal vertices once, numbered by first use.
template<class Vertex>
class Welder {
public:
    static_assert(std::is_trivially_copyable_v<Vertex>);
    Welder(std::vector<Vertex>& out,std::size_t expected):out_(out),slots_(std::bit_ceil(std::max<std::size_t>(16,expected*2)),kEmpty){}
    std::uint32_t operator()(const Vertex& v){
        std::uint64_t hash=1469598103934665603ULL;
        const auto* bytes=reinterpret_cast<const unsigned char*>(&v);
        for(std::size_t at=0;at<sizeof(Vertex);at+=4){
            std::uint32_t word=0;std::memcpy(&word,bytes+at,std::min<std::size_t>(4,sizeof(Vertex)-at));
            hash=(hash^word)*1099511628211ULL;hash^=hash>>29;
        }
        for(auto slot=std::size_t(hash)&(slots_.size()-1);;slot=(slot+1)&(slots_.size()-1)){
            if(slots_[slot]==kEmpty){slots_[slot]=static_cast<std::uint32_t>(out_.size());out_.push_back(v);return slots_[slot];}
            if(std::memcmp(&out_[slots_[slot]],&v,sizeof(Vertex))==0)return slots_[slot];
        }
    }
private:
    static constexpr std::uint32_t kEmpty=0xFFFFFFFFU;
    std::vector<Vertex>& out_;std::vector<std::uint32_t> slots_;
};
}  // namespace detail

// `vertices`: the world triangles with their uploaded flags. `skip`: vertex ranges drawn by another pass (mirrors).
template<class Vertex>
[[nodiscard]] World<Vertex> Build(std::span<const Vertex> vertices,std::span<const std::pair<unsigned,unsigned>> skip={},
    const Options& options={}){
    World<Vertex> world;
    if(vertices.size()%3||vertices.size()>=0xFFFFFFFFU||!options.max_triangles||!(options.cell_m>0))return world;
    const auto skipped=[&](std::size_t v){return std::ranges::any_of(skip,[&](const auto& r){return v>=r.first&&v<std::size_t(r.first)+r.second;});};
    std::vector<detail::Face> faces;faces.reserve(vertices.size()/3);
    std::vector<std::uint32_t> sky;
    for(std::uint32_t v=0;v+2<vertices.size();v+=3){
        std::uint32_t flags=0;bool lit=true;
        for(unsigned k=0;k<3;++k){flags|=vertices[v+k].polygon_flags;lit=lit&&vertices[v+k].has_lightmap!=0;}
        const auto surface=ClassOf(flags,lit);
        if(surface==kHidden||skipped(v))continue;
        ++world.source_triangles;
        if(surface==kSky){sky.push_back(v);continue;}
        detail::Face face;face.source=v;face.surface=surface;
        // One sees through masked and special faces: their back is no less visible than their front.
        face.two_sided=(flags&surface_pass::kTwoSided)||surface==kMasked||surface==kSpecial;
        std::array<std::int32_t,3> cell{};
        for(unsigned a=0;a<3;++a){
            float sum=0;
            for(unsigned k=0;k<3;++k){face.p[k][a]=vertices[v+k].position[a];sum+=vertices[v+k].position[a];}
            const float centre=sum/3;
            cell[a]=std::isfinite(centre)?static_cast<std::int32_t>(std::clamp(std::floor(centre/options.cell_m),-1e6F,1e6F)):0;
        }
        for(unsigned k=0;k<3;++k)face.box.Add({vertices[v+k].position[0],vertices[v+k].position[1],vertices[v+k].position[2]});
        face.cell=perf::MortonKey(cell);
        face.normal=detail::Cross(detail::Sub(face.p[1],face.p[0]),detail::Sub(face.p[2],face.p[0]));
        const double length=std::sqrt(detail::Dot(face.normal,face.normal));
        // Three corners on a line still count: snapped to the pixel grid they fill the crack between a long
        // edge and the two short ones beside it. Two equal corners never cover a pixel.
        if(face.p[0]==face.p[1]||face.p[1]==face.p[2]||face.p[2]==face.p[0]){--world.source_triangles;continue;}
        if(length>0)for(auto& n:face.normal)n/=length;
        face.d=detail::Dot(face.normal,face.p[0]);
        faces.push_back(face);
    }
    // Class, then cell, then cooked order; a full cell opens another cluster.
    std::ranges::stable_sort(faces,[](const auto& a,const auto& b){return a.surface!=b.surface?a.surface<b.surface:a.cell<b.cell;});
    std::uint32_t cluster=0,filled=0;
    for(std::size_t i=0;i<faces.size();++i){
        if(i&&(faces[i].surface!=faces[i-1].surface||faces[i].cell!=faces[i-1].cell||filled>=options.max_triangles)){++cluster;filled=0;}
        faces[i].cluster=cluster;++filled;
    }
    const auto ordered=detail::OrderedFaces(faces,options.tie_m);

    detail::Welder<Vertex> weld(world.vertices,vertices.size());
    const auto emit=[&](std::uint32_t v,bool both_sides){
        std::array<std::uint32_t,3> i{};
        for(unsigned k=0;k<3;++k)i[k]=weld(vertices[v+k]);
        world.indices.insert(world.indices.end(),i.begin(),i.end());
        if(both_sides)world.indices.insert(world.indices.end(),{i[0],i[2],i[1]});  // first vertex stays: it carries the flat values
    };
    std::vector<std::uint32_t> first;
    for(std::uint32_t f=0;f<faces.size();++f)if(ordered[f])first.push_back(f);
    std::ranges::sort(first,[&](auto a,auto b){
        const auto& x=faces[a];const auto& y=faces[b];
        return options.cell_order&&x.cell!=y.cell?x.cell<y.cell:x.source<y.source;});
    for(const auto f:first){emit(faces[f].source,false);world.ordered_wood+=faces[f].surface==kWood;}
    world.ordered={0,static_cast<std::uint32_t>(world.indices.size())};
    for(const auto v:sky)emit(v,false);
    world.sky={world.ordered.count,static_cast<std::uint32_t>(world.indices.size())-world.ordered.count};
    std::uint32_t open=0xFFFFFFFFU;
    for(std::size_t f=0;f<faces.size();++f){
        if(ordered[f])continue;
        const auto& face=faces[f];auto& list=world.clusters[face.surface];
        if(face.cluster!=open){list.push_back({static_cast<std::uint32_t>(world.indices.size()),0,{}});open=face.cluster;}
        emit(face.source,face.two_sided);world.two_sided+=face.two_sided;
        auto& chunk=list.back();
        chunk.count=static_cast<std::uint32_t>(world.indices.size())-chunk.first;chunk.bounds.Merge(face.box);
    }
    for(const auto& [front,back]:{std::pair{kPlain,kPlainBack},std::pair{kWood,kWoodBack}}){
        open=0xFFFFFFFFU;
        for(std::size_t f=0;f<faces.size();++f){
            const auto& face=faces[f];
            if(ordered[f]||face.two_sided||face.surface!=front)continue;
            auto& list=world.clusters[back];
            if(face.cluster!=open){list.push_back({static_cast<std::uint32_t>(world.indices.size()),0,{}});open=face.cluster;}
            const auto at=world.indices.size();emit(face.source,false);
            std::swap(world.indices[at+1],world.indices[at+2]);
            list.back().count+=3;list.back().bounds.Merge(face.box);
        }
    }
    for(auto& list:world.clusters)for(auto& chunk:list)for(unsigned a=0;a<3;++a){
        chunk.bounds.minimum[a]-=options.bounds_margin_m;chunk.bounds.maximum[a]+=options.bounds_margin_m;}
    world.vertices.shrink_to_fit();world.indices.shrink_to_fit();
    return world;
}

// ---- Draw list ------------------------------------------------------------
struct RunOptions {
    std::size_t max_draws=128;
    std::uint32_t max_clusters=16;     // per run, so that sorting still means something
    float minimum_angular_radius=0;    // 0: nothing is too small to draw
    bool near_first=true;
};
struct Run { std::uint32_t first=0,count=0,clusters=0;perf::Bounds bounds;float distance=0; };

[[nodiscard]] inline float DistanceSquared(const perf::Bounds& b,const perf::Vec3& eye){
    float sum=0;
    for(unsigned a=0;a<3;++a){const float d=eye[a]-std::clamp(eye[a],b.minimum[a],b.maximum[a]);sum+=d*d;}
    return sum;
}

// Visible clusters of one class: neighbours joined, nearest first. Above max_draws the smallest hidden
// gaps are drawn as well (and a run may then hold more clusters than max_clusters).
inline perf::CullStats VisibleRuns(std::span<const perf::WorldChunk> clusters,const perf::Frustum& frustum,const perf::Vec3& eye,
    const RunOptions& options,std::vector<Run>& out){
    out.clear();perf::CullStats stats;stats.chunks=clusters.size();
    for(const auto& c:clusters){
        if(!c.always&&(!perf::Visible(frustum,c.bounds)||perf::Negligible(c.bounds,eye,options.minimum_angular_radius)))continue;
        ++stats.visible;
        if(!out.empty()&&out.back().first+out.back().count==c.first&&out.back().clusters<options.max_clusters){
            out.back().count+=c.count;++out.back().clusters;out.back().bounds.Merge(c.bounds);
        }else out.push_back({c.first,c.count,1,c.bounds,0});
    }
    if(options.max_draws&&out.size()>options.max_draws){
        const auto gap=[&](std::size_t i){return out[i].first-(out[i-1].first+out[i-1].count);};
        const auto merges=out.size()-options.max_draws;
        std::vector<std::size_t> joints(out.size()-1);std::iota(joints.begin(),joints.end(),std::size_t(1));
        std::ranges::nth_element(joints,joints.begin()+std::ptrdiff_t(merges-1),[&](auto a,auto b){return gap(a)!=gap(b)?gap(a)<gap(b):a<b;});
        std::vector<char> join(out.size(),0);
        for(std::size_t i=0;i<merges;++i)join[joints[i]]=1;
        std::size_t kept=0;
        for(std::size_t i=1;i<out.size();++i){
            if(!join[i]){out[++kept]=out[i];continue;}
            auto& run=out[kept];
            run.count=out[i].first+out[i].count-run.first;run.clusters+=out[i].clusters;run.bounds.Merge(out[i].bounds);
        }
        out.resize(kept+1);
    }
    if(options.near_first){
        for(auto& run:out)run.distance=DistanceSquared(run.bounds,eye);
        std::ranges::sort(out,[](const auto& a,const auto& b){return a.distance!=b.distance?a.distance<b.distance:a.first<b.first;});
    }
    stats.ranges=out.size();
    for(const auto& run:out)stats.vertices+=run.count;
    return stats;
}

}  // namespace hpvr::quest::static_world
