#pragma once
// Indexed copy of everything the scene draws from baked frames: actors, props, movers, pickups, knights.
//  * two corners become one vertex only when they are equal in every frame of the mesh, so one index list
//    serves all frames;
//  * what changes from frame to frame (position, light) is stored per frame, the rest once per mesh;
//  * every mesh has two index lists: the faces as cooked, for blended draws, and the visible faces in an order
//    that reuses transformed vertices. Faces that can tie in the depth test keep their cooked order there;
//  * every frame has its box, so a draw outside the view costs nothing.
// Built at load from the cooked vertices; the cook and its files do not change. Pure and host-tested.
#include "hpvr/quest_perf_budget.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <future>
#include <limits>
#include <map>
#include <span>
#include <vector>

namespace hpvr::quest::mesh_cache {

struct Block { std::uint32_t first{},count{},frames=1; };  // frames*count cooked vertices
struct Source { std::vector<Block> blocks; };              // the same faces in every frame of every block

inline constexpr std::uint32_t kWorldOnly=0x58000000U;     // menu, reflecting floor, sky room: the mesh shaders leave these out

struct FrameVertex { float position[3];std::uint32_t packed_light; };
struct FaceVertex { float texture_uv[2];std::uint32_t polygon_flags;std::uint16_t texture_layer,has_lightmap; };
static_assert(sizeof(FrameVertex)==16&&sizeof(FaceVertex)==16);

struct Mesh {
    std::uint32_t corners{},vertices{};    // of one frame: before and after welding
    std::uint32_t first_face{};            // in Cache::faces
    std::uint32_t first_index{};           // in Cache::indices: `corners` as cooked, then `ordered` for the opaque passes
    std::uint32_t ordered{};
    std::uint32_t flags{};                 // polygon flags of all faces
};
struct Range {
    std::uint32_t first{},corners{},frames{},mesh{};
    std::uint32_t first_vertex{};          // frame 0 in Cache::frame_vertices
    std::uint32_t first_box{};             // frame 0 in Cache::boxes
    [[nodiscard]] std::uint32_t end() const{return first+corners*frames;}
};
struct Cache {
    std::vector<Mesh> meshes;
    std::vector<Range> ranges;             // by first cooked vertex, never overlapping
    std::vector<FrameVertex> frame_vertices;
    std::vector<FaceVertex> faces;
    std::vector<std::uint16_t> indices;
    std::vector<perf::Bounds> boxes;
    std::size_t rejected=0;                // sources left to the cooked vertices
    [[nodiscard]] bool empty() const{return ranges.empty();}
    [[nodiscard]] const Range* Find(std::uint32_t vertex) const{
        auto next=std::ranges::upper_bound(ranges,vertex,{},&Range::first);
        if(next==ranges.begin())return nullptr;
        --next;return vertex<next->end()?&*next:nullptr;
    }
    // Every triangle of [first,first+count) has a range.
    [[nodiscard]] bool Covers(std::uint32_t first,std::uint32_t count) const{
        for(const std::uint64_t end=std::uint64_t(first)+count;first<end;){
            const auto* range=Find(first);
            if(!range||(first-range->first)%3)return false;
            first=range->end();
        }
        return true;
    }
};

// What to draw for the part of a cooked draw that lies in one frame of one mesh.
struct Piece { const Range* range{};const Mesh* mesh{};std::uint32_t frame{},corner{},count{}; };
// Splits a covered cooked range at mesh and frame borders.
template<class Visit>
void Pieces(const Cache& cache,std::uint32_t first,std::uint32_t count,Visit visit){
    for(const std::uint64_t end=std::uint64_t(first)+count;first<end;){
        const auto* range=cache.Find(first);
        if(!range)return;
        Piece piece{range,&cache.meshes[range->mesh],(first-range->first)/range->corners,(first-range->first)%range->corners,0};
        piece.count=static_cast<std::uint32_t>(std::min<std::uint64_t>(end-first,range->corners-piece.corner));
        visit(piece);first+=piece.count;
    }
}

namespace detail {
using Point=perf::Vec3;
inline Point Sub(const Point& a,const Point& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
inline Point Cross(const Point& a,const Point& b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
inline float Dot(const Point& a,const Point& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}

struct Face { std::array<Point,3> p{};Point normal{},low{},high{};bool flat{}; };
inline Face MakeFace(const Point& a,const Point& b,const Point& c){
    Face f;f.p={a,b,c};f.normal=Cross(Sub(b,a),Sub(c,a));
    const float length=std::sqrt(Dot(f.normal,f.normal));
    f.flat=!(length>1e-12F);
    if(!f.flat)for(auto& n:f.normal)n/=length;
    for(unsigned x=0;x<3;++x){f.low[x]=std::min({a[x],b[x],c[x]});f.high[x]=std::max({a[x],b[x],c[x]});}
    return f;
}
// Two faces closer than this may get the same depth somewhere in view.
inline constexpr float kTieMeters=.005F;
inline constexpr float kTouchMeters=1e-4F;  // sharing an edge is no overlap
inline constexpr float kFlatEdge=.99999F;   // cosine: the two faces go on in one plane
inline bool CanTie(const Face& a,const Face& b){
    // Folded along a shared edge: where both faces lie on one side of it in the picture, its pixels have one depth.
    unsigned shared=0;for(const auto& p:a.p)for(const auto& q:b.p)shared+=p==q?1U:0U;
    if(shared>=2&&Dot(a.normal,b.normal)<kFlatEdge)return true;
    for(unsigned x=0;x<3;++x)if(a.low[x]>b.high[x]+kTieMeters||b.low[x]>a.high[x]+kTieMeters)return false;
    for(unsigned k=0;k<3;++k)if(std::abs(Dot(a.normal,Sub(b.p[k],a.p[0])))>kTieMeters||
        std::abs(Dot(b.normal,Sub(a.p[k],b.p[0])))>kTieMeters)return false;
    // Same plane: separated along an edge normal of either face?
    for(const auto* face:{&a,&b})for(unsigned k=0;k<3;++k){
        auto axis=Cross(face->normal,Sub(face->p[(k+1)%3],face->p[k]));
        const float length=std::sqrt(Dot(axis,axis));if(!(length>0))continue;
        std::array<float,2> low{1e30F,1e30F},high{-1e30F,-1e30F};
        for(unsigned s=0;s<2;++s)for(const auto& p:(s?b:a).p){const float d=Dot(axis,p)/length;low[s]=std::min(low[s],d);high[s]=std::max(high[s],d);}
        if(std::min(high[0],high[1])-std::max(low[0],low[1])<=kTouchMeters)return false;
    }
    return true;
}

// Forsyth's greedy order for a small vertex cache. `after[t]` lists later faces that must stay behind face t.
inline std::vector<std::uint32_t> ReuseOrder(std::span<const std::uint16_t> corners,std::uint32_t vertices,
    const std::vector<std::vector<std::uint32_t>>& after){
    constexpr std::size_t kSlots=32;
    const auto faces=static_cast<std::uint32_t>(corners.size()/3);
    std::vector<std::uint32_t> start(vertices+1U,0),of(corners.size()),left(vertices,0),blocked(faces,0),out;out.reserve(faces);
    for(const auto v:corners)++start[v+1U];
    for(std::uint32_t v=0;v<vertices;++v){left[v]=start[v+1];start[v+1]+=start[v];}
    {auto at=start;for(std::uint32_t c=0;c<corners.size();++c)of[at[corners[c]]++]=c/3;}
    for(const auto& later:after)for(const auto t:later)++blocked[t];
    std::vector<char> done(faces,0);
    std::vector<std::int32_t> slot(vertices,-1);
    std::vector<std::uint32_t> cache,next;
    static const auto kCached=[]{std::array<float,kSlots> s{};
        for(std::size_t i=0;i<kSlots;++i)s[i]=i<3?.75F:std::pow(1.0F-float(i-3)/float(kSlots-3),1.5F);return s;}();
    static const auto kRare=[]{std::array<float,64> s{};for(std::size_t i=1;i<s.size();++i)s[i]=2.0F/std::sqrt(float(i));return s;}();
    const auto score=[&](std::uint32_t v){return (slot[v]>=0?kCached[std::size_t(slot[v])]:0.0F)+kRare[std::min<std::uint32_t>(left[v],63)];};
    std::uint32_t oldest=0;
    while(out.size()<faces){
        std::uint32_t best=faces;float best_score=-1;
        for(const auto v:cache)for(auto k=start[v];k<start[v+1];++k){
            const auto t=of[k];if(done[t]||blocked[t])continue;
            const float s=score(corners[t*3])+score(corners[t*3+1])+score(corners[t*3+2]);
            if(s>best_score||(s==best_score&&t<best)){best=t;best_score=s;}
        }
        // Nothing near: the first face left as cooked. All faces it has to follow are drawn already.
        if(best==faces){while(done[oldest])++oldest;best=oldest;}
        done[best]=1;out.push_back(best);
        for(const auto t:after[best])--blocked[t];
        next.clear();
        for(unsigned k=0;k<3;++k){const std::uint32_t v=corners[best*3+k];--left[v];if(std::ranges::find(next,v)==next.end())next.push_back(v);}
        const auto fresh=next.size();
        for(const auto v:cache)if(std::find(next.begin(),next.begin()+std::ptrdiff_t(fresh),v)==next.begin()+std::ptrdiff_t(fresh))next.push_back(v);
        for(const auto v:cache)slot[v]=-1;
        if(next.size()>kSlots)next.resize(kSlots);
        cache.swap(next);
        for(std::size_t i=0;i<cache.size();++i)slot[cache[i]]=static_cast<std::int32_t>(i);
    }
    return out;
}
}  // namespace detail

// Later faces that may tie with an earlier one in this frame, listed at the earlier face.
template<class PointOf>
void AddTies(std::uint32_t faces,PointOf point,std::vector<std::vector<std::uint32_t>>& after){
    std::vector<detail::Face> list(faces);perf::Bounds all;
    for(std::uint32_t t=0;t<faces;++t){list[t]=detail::MakeFace(point(t*3),point(t*3+1),point(t*3+2));all.Add(list[t].low);all.Add(list[t].high);}
    unsigned axis=0;for(unsigned x=1;x<3;++x)if(all.maximum[x]-all.minimum[x]>all.maximum[axis]-all.minimum[axis])axis=x;
    const unsigned u=(axis+1)%3,v=(axis+2)%3;
    struct Span { float low,high,low_u,high_u,low_v,high_v;std::uint32_t face; };
    std::vector<Span> order;order.reserve(faces);
    for(std::uint32_t t=0;t<faces;++t)if(const auto& f=list[t];!f.flat)
        order.push_back({f.low[axis],f.high[axis]+detail::kTieMeters,f.low[u],f.high[u]+detail::kTieMeters,f.low[v],f.high[v]+detail::kTieMeters,t});
    std::ranges::sort(order,[](const Span& a,const Span& b){return a.low!=b.low?a.low<b.low:a.face<b.face;});
    for(std::size_t i=0;i<order.size();++i){
        const auto& a=order[i];
        for(std::size_t j=i+1;j<order.size()&&order[j].low<=a.high;++j){
            const auto& b=order[j];
            if(b.low_u>a.high_u||a.low_u>b.high_u||b.low_v>a.high_v||a.low_v>b.high_v)continue;
            const auto first=std::min(a.face,b.face),second=std::max(a.face,b.face);
            if(detail::CanTie(list[first],list[second])&&std::ranges::find(after[first],second)==after[first].end())after[first].push_back(second);
        }
    }
}

namespace detail {
// One welded mesh with its own streams; Build joins them.
struct Part { Cache cache;bool rejected=false; };

template<class Vertex>
struct Words {
    static_assert(offsetof(Vertex,position)==0&&offsetof(Vertex,packed_light)+4==sizeof(Vertex)&&sizeof(Vertex)%4==0);
    static constexpr std::size_t kCount=sizeof(Vertex)/4;
    std::array<std::uint32_t,kCount> w;
    explicit Words(const Vertex& v){std::memcpy(w.data(),&v,sizeof(v));}
    [[nodiscard]] bool SameFrame(const Words& o) const{return !((w[0]^o.w[0])|(w[1]^o.w[1])|(w[2]^o.w[2])|(w[kCount-1]^o.w[kCount-1]));}
    [[nodiscard]] bool SameFace(const Words& o) const{std::uint32_t d=0;for(std::size_t i=3;i+1<kCount;++i)d|=w[i]^o.w[i];return !d;}
    [[nodiscard]] std::size_t Hash(std::uint32_t seed,bool with_face) const{
        std::uint64_t h=seed*0x9E3779B97F4A7C15ULL;
        for(std::size_t i=0;i<kCount;++i)if(with_face||i<3||i+1==kCount)h=(std::rotl(h,23)^w[i])*0x9E3779B97F4A7C15ULL;
        return static_cast<std::size_t>(h>>20);
    }
};

// `blocks` have one size and lie inside `vertices`. False: the faces differ between frames, or are not for a mesh.
template<class Vertex,class FlagsOf>
bool Weld(std::span<const Vertex> vertices,std::span<const Block> blocks,FlagsOf flags_of,Cache& cache){
    using W=Words<Vertex>;
    constexpr auto kNone=std::numeric_limits<std::uint32_t>::max();
    const auto corners=blocks.front().count;
    const Vertex* const base=vertices.data()+blocks.front().first;
    Mesh mesh;mesh.corners=corners;
    std::vector<std::uint32_t> flags(corners);
    for(std::uint32_t c=0;c<corners;++c){
        flags[c]=flags_of(blocks.front().first+c);mesh.flags|=flags[c];
        if(base[c].has_lightmap||base[c].texture_layer>0xffffU||(flags[c]&kWorldOnly))return false;
    }
    // Classes of corners that are equal in all frames seen so far, named by their first corner.
    std::vector<std::uint32_t> rep(corners,0),old,moved(corners),slots(std::bit_ceil(std::size_t(corners)*2U));
    const auto split=[&](const Vertex* frame,bool with_face){
        old=rep;std::ranges::fill(slots,kNone);
        for(const auto c:moved){
            const W own(frame[c]);
            auto at=own.Hash(old[c],with_face)&(slots.size()-1);
            while(slots[at]!=kNone){
                const auto o=slots[at];const W other(frame[o]);
                if(old[o]==old[c]&&other.SameFrame(own)&&(!with_face||other.SameFace(own)))break;
                at=(at+1)&(slots.size()-1);
            }
            if(slots[at]==kNone)slots[at]=c;
            rep[c]=slots[at];
        }
    };
    for(std::uint32_t c=0;c<corners;++c)moved[c]=c;
    split(base,true);
    std::uint32_t frames=0;
    for(const auto& block:blocks){
        frames+=block.frames;
        for(std::uint32_t f=0;f<block.frames;++f){
            const Vertex* const frame=vertices.data()+block.first+std::size_t(f)*corners;
            if(frame==base)continue;
            moved.clear();bool same=true;
            for(std::uint32_t c=0;c<corners;++c){
                const W own(frame[c]);
                same&=own.SameFace(W(base[c]));
                if(rep[c]!=c&&!own.SameFrame(W(frame[rep[c]])))moved.push_back(c);
            }
            if(!same)return false;
            if(!moved.empty())split(frame,false);
        }
    }
    std::vector<std::uint32_t> compact(corners),first_corner;
    for(std::uint32_t c=0;c<corners;++c)if(rep[c]==c){compact[c]=static_cast<std::uint32_t>(first_corner.size());first_corner.push_back(c);}
    mesh.vertices=static_cast<std::uint32_t>(first_corner.size());
    if(mesh.vertices>65535U)return false;

    // The faces that are drawn, ordered for vertex reuse. Ties are looked for in up to four frames.
    std::vector<std::uint32_t> visible;
    for(std::uint32_t t=0;t<corners/3;++t)if(!(flags[t*3]&flags[t*3+1]&flags[t*3+2]&1U))visible.push_back(t);
    std::vector<std::vector<std::uint32_t>> after(visible.size());
    const std::uint32_t step=(frames+3U)/4U;std::uint32_t passed=0;
    for(const auto& block:blocks)for(std::uint32_t f=0;f<block.frames;++f)if(passed++%step==0){
        const Vertex* const frame=vertices.data()+block.first+std::size_t(f)*corners;
        AddTies(static_cast<std::uint32_t>(visible.size()),[&](std::uint32_t i){
            const auto& p=frame[visible[i/3]*3+i%3].position;return perf::Vec3{p[0],p[1],p[2]};},after);
    }
    std::vector<std::uint16_t> list;list.reserve(visible.size()*3);
    for(const auto t:visible)for(unsigned k=0;k<3;++k)list.push_back(static_cast<std::uint16_t>(compact[rep[t*3+k]]));
    const auto order=ReuseOrder(list,mesh.vertices,after);
    // Vertices are stored in the order of their first use.
    std::vector<std::uint32_t> named(mesh.vertices,kNone),corner_of;corner_of.reserve(mesh.vertices);
    const auto name=[&](std::uint32_t v){
        if(named[v]==kNone){named[v]=static_cast<std::uint32_t>(corner_of.size());corner_of.push_back(first_corner[v]);}
        return static_cast<std::uint16_t>(named[v]);};
    mesh.ordered=static_cast<std::uint32_t>(list.size());
    cache.indices.resize(corners+list.size());
    for(std::size_t i=0;i<order.size();++i)for(unsigned k=0;k<3;++k)cache.indices[corners+i*3+k]=name(list[order[i]*3+k]);
    for(std::uint32_t c=0;c<corners;++c)cache.indices[c]=name(compact[rep[c]]);
    for(const auto c:corner_of)cache.faces.push_back({{base[c].texture_uv[0],base[c].texture_uv[1]},flags[c],static_cast<std::uint16_t>(base[c].texture_layer),0});
    cache.meshes.push_back(mesh);
    cache.frame_vertices.resize(std::size_t(frames)*mesh.vertices);cache.boxes.reserve(frames);
    std::uint32_t at=0;
    for(const auto& block:blocks){
        cache.ranges.push_back({block.first,corners,block.frames,0,at,static_cast<std::uint32_t>(cache.boxes.size())});
        for(std::uint32_t f=0;f<block.frames;++f){
            const Vertex* const frame=vertices.data()+block.first+std::size_t(f)*corners;
            perf::Bounds box;
            for(const auto c:corner_of){
                const auto& v=frame[c];
                cache.frame_vertices[at++]={{v.position[0],v.position[1],v.position[2]},v.packed_light};
                box.Add({v.position[0],v.position[1],v.position[2]});
            }
            cache.boxes.push_back(box);
        }
    }
    return true;
}
template<class T>
void Append(std::vector<T>& to,std::vector<T>& from){to.insert(to.end(),from.begin(),from.end());std::vector<T>().swap(from);}
}  // namespace detail

// `flags_of(i)`: the flags of cooked vertex i as the shaders see them; called from `threads` threads. Faces with bit 0
// are never drawn. A source whose frames differ in more than position and light becomes one mesh per block.
template<class Vertex,class FlagsOf>
[[nodiscard]] Cache Build(std::span<const Vertex> vertices,std::span<const Source> sources,FlagsOf flags_of,unsigned threads=3){
    std::vector<std::vector<Block>> work;
    std::map<std::uint32_t,std::uint32_t> taken;  // first -> end
    std::size_t rejected=0;
    for(const auto& source:sources){
        std::vector<Block> blocks;bool valid=true;
        for(const auto& block:source.blocks){
            if(!block.count||!block.frames)continue;
            const auto end=std::uint64_t(block.first)+std::uint64_t(block.count)*block.frames;
            if(block.count%3||end>vertices.size()){valid=false;continue;}
            const auto next=taken.lower_bound(block.first);
            if(next!=taken.end()&&next->first==block.first&&next->second==end)continue;  // shared by several pickups
            if((next!=taken.end()&&next->first<end)||(next!=taken.begin()&&std::prev(next)->second>block.first)||
                (!blocks.empty()&&blocks.front().count!=block.count)){valid=false;continue;}
            taken.emplace(block.first,static_cast<std::uint32_t>(end));blocks.push_back(block);
        }
        if(!valid)++rejected;
        if(!blocks.empty())work.push_back(std::move(blocks));
    }
    std::vector<std::vector<detail::Part>> parts(work.size());
    std::atomic<std::size_t> next{0};
    const auto run=[&]{
        for(std::size_t i;(i=next.fetch_add(1))<work.size();){
            parts[i].resize(1);
            if(detail::Weld(vertices,std::span<const Block>(work[i]),flags_of,parts[i][0].cache))continue;
            parts[i].clear();parts[i].resize(work[i].size());
            for(std::size_t b=0;b<work[i].size();++b){
                auto& part=parts[i][b];
                if(!detail::Weld(vertices,std::span<const Block>(&work[i][b],1),flags_of,part.cache)){part.cache={};part.rejected=true;}
            }
        }
    };
    {
        std::vector<std::future<void>> helpers;
        for(unsigned t=1;t<threads&&t<work.size();++t)helpers.push_back(std::async(std::launch::async,run));
        run();
        for(auto& helper:helpers)helper.get();
    }
    Cache cache;cache.rejected=rejected;
    std::size_t frame_vertices=0,faces=0,indices=0,boxes=0;
    for(const auto& list:parts)for(const auto& p:list){
        frame_vertices+=p.cache.frame_vertices.size();faces+=p.cache.faces.size();indices+=p.cache.indices.size();boxes+=p.cache.boxes.size();}
    cache.frame_vertices.reserve(frame_vertices);cache.faces.reserve(faces);cache.indices.reserve(indices);cache.boxes.reserve(boxes);
    for(auto& list:parts)for(auto& p:list){
        if(p.rejected){++cache.rejected;continue;}
        auto mesh=p.cache.meshes.front();
        mesh.first_face=static_cast<std::uint32_t>(cache.faces.size());mesh.first_index=static_cast<std::uint32_t>(cache.indices.size());
        for(auto range:p.cache.ranges){
            range.mesh=static_cast<std::uint32_t>(cache.meshes.size());
            range.first_vertex+=static_cast<std::uint32_t>(cache.frame_vertices.size());range.first_box+=static_cast<std::uint32_t>(cache.boxes.size());
            cache.ranges.push_back(range);
        }
        cache.meshes.push_back(mesh);
        detail::Append(cache.frame_vertices,p.cache.frame_vertices);detail::Append(cache.faces,p.cache.faces);
        detail::Append(cache.indices,p.cache.indices);detail::Append(cache.boxes,p.cache.boxes);
    }
    std::ranges::sort(cache.ranges,{},&Range::first);
    return cache;
}

// Nothing of the box can reach the picture through this model-view-projection matrix (0<=z<=w).
[[nodiscard]] inline bool Outside(const perf::Mat4& m,const perf::Bounds& b){
    if(!b.valid())return false;
    unsigned outside=0x3fU;
    for(unsigned corner=0;corner<8;++corner){
        const perf::Vec3 p{corner&1U?b.maximum[0]:b.minimum[0],corner&2U?b.maximum[1]:b.minimum[1],corner&4U?b.maximum[2]:b.minimum[2]};
        std::array<float,4> c{};
        for(unsigned r=0;r<4;++r)c[r]=m[r]*p[0]+m[4+r]*p[1]+m[8+r]*p[2]+m[12+r];
        const float slack=1e-4F*(1.0F+std::abs(c[3]));  // rounding here and on the GPU
        unsigned here=0;
        here|=c[0]<-c[3]-slack?1U:0U;here|=c[0]>c[3]+slack?2U:0U;here|=c[1]<-c[3]-slack?4U:0U;here|=c[1]>c[3]+slack?8U:0U;
        here|=c[2]<-slack?16U:0U;here|=c[2]>c[3]+slack?32U:0U;
        outside&=here;
        if(!outside)return false;
    }
    return true;
}

// Transformed vertices of an index list with a first-in first-out cache of `slots` entries: the measure of vertex work.
[[nodiscard]] inline std::size_t Transformed(std::span<const std::uint16_t> indices,std::size_t slots=16){
    std::vector<std::uint32_t> entry;std::size_t misses=0;
    for(const auto i:indices){
        if(i>=entry.size())entry.resize(std::size_t(i)+1,0);
        if(!entry[i]||misses-entry[i]>=slots){++misses;entry[i]=static_cast<std::uint32_t>(misses);}
    }
    return misses;
}
}  // namespace hpvr::quest::mesh_cache
