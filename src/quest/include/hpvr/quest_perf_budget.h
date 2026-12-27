#pragma once
// Quest 3 per-map performance budgets and the draw-side reductions
// the renderer applies on developer-preview rows (maps 6-28):
//  * world BSP clusters: at load the cooked world triangles are bucketed into
//    8 m cells behind an index buffer (the vertex buffer keeps its cooked
//    order); per eye only the clusters inside the view frustum (and not
//    sub-pixel far away) are drawn, adjacent clusters merged, at most 48 draws;
//    eye-relative sky triangles (kEyeRelativeSkyFlag) sit in "always" clusters
//    that are never culled, since the vertex shader moves them to the eye;
//  * bounding-sphere culling for characters, movers and props;
//  * torch flames batched into one draw (instead of 10 draws per torch), under a
//    nearest-first buffer cap that no retail row reaches.
// Pure and host-tested (quest_perf_budget_tests.cpp); the cook is untouched, so
// no CookRevision moves, and maps 0-5 (UsesPreviewDrawCulling false) are not culled. Quest build
// only (RendererCullsRow): PCVR draws every preview row unchanged.
// The world part describes the old path (switch static=0). The static world
// (quest_static_world.h) culls the world and the actors on every map, on PCVR too.
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace hpvr::quest::perf {

using Vec3=std::array<float,3>;
using Mat4=std::array<float,16>;  // column-major, Vulkan clip space (0<=z<=w)

// Quest 3 budgets.
struct Budget {
    std::size_t draws_per_eye=300,triangles_per_eye=250000,particles=1536,voices=12,ambient_voices=6,
        torch_flames=128;  // batched torch buffer: above the most TorchFire of any row (70, Lev3_Dungeon)
    double texture_mib=48,lightmap_mib=16,vertex_mib=256,cook_mib=150;
};
inline constexpr Budget kQuest3Budget{};

// Rows whose draw path culls: every developer-preview row, shipped or not
// (HasDeveloperPreviewRules keeps the flag when chapter 2 ships). Maps 0-5 never.
[[nodiscard]] constexpr bool UsesPreviewDrawCulling(unsigned map_id){return HasDeveloperPreviewRules(map_id);}
// The reductions are Quest-only: the PCVR build (HPVR_PCVR, same quest_scene.cpp)
// keeps the full world draw, every torch and per-draw submission, so PCVR
// visuals do not change. The only lossy step on Quest is the sub-pixel far skip.
// HPVR_BENCH_QUEST_DRAW: a PC bench build that draws along the headset path.
#if defined(HPVR_PCVR)&&!defined(HPVR_BENCH_QUEST_DRAW)
inline constexpr bool kQuestDrawReductions=false;
#else
inline constexpr bool kQuestDrawReductions=true;
#endif
[[nodiscard]] constexpr bool RendererCullsRow(unsigned map_id,bool quest_build=kQuestDrawReductions){
    return quest_build&&UsesPreviewDrawCulling(map_id);}

struct Bounds {
    Vec3 minimum{1e30F,1e30F,1e30F},maximum{-1e30F,-1e30F,-1e30F};
    void Add(const Vec3& p){for(unsigned a=0;a<3;++a){minimum[a]=std::min(minimum[a],p[a]);maximum[a]=std::max(maximum[a],p[a]);}}
    void Merge(const Bounds& b){if(b.valid()){Add(b.minimum);Add(b.maximum);}}
    [[nodiscard]] bool valid() const{return minimum[0]<=maximum[0]&&minimum[1]<=maximum[1]&&minimum[2]<=maximum[2];}
    [[nodiscard]] float extent() const{return valid()?std::max({maximum[0]-minimum[0],maximum[1]-minimum[1],maximum[2]-minimum[2]}):0.0F;}
    [[nodiscard]] Vec3 center() const{return {(minimum[0]+maximum[0])*.5F,(minimum[1]+maximum[1])*.5F,(minimum[2]+maximum[2])*.5F};}
    [[nodiscard]] float radius() const{
        if(!valid())return 0;const float x=maximum[0]-minimum[0],y=maximum[1]-minimum[1],z=maximum[2]-minimum[2];
        return .5F*std::sqrt(x*x+y*y+z*z);}
};
struct Sphere { Vec3 center{}; float radius{-1}; [[nodiscard]] bool valid() const{return radius>=0;} };
[[nodiscard]] inline Sphere SphereOf(const Bounds& b){return b.valid()?Sphere{b.center(),b.radius()}:Sphere{};}

// Point and sphere through a rigid (possibly uniformly scaled) column-major model.
[[nodiscard]] inline Vec3 TransformPoint(const Mat4& m,const Vec3& p){
    return {m[0]*p[0]+m[4]*p[1]+m[8]*p[2]+m[12],m[1]*p[0]+m[5]*p[1]+m[9]*p[2]+m[13],m[2]*p[0]+m[6]*p[1]+m[10]*p[2]+m[14]};
}
[[nodiscard]] inline Sphere TransformSphere(const Mat4& m,const Sphere& s){
    if(!s.valid())return s;
    float scale=0;for(unsigned c=0;c<3;++c)scale=std::max(scale,std::sqrt(m[c*4]*m[c*4]+m[c*4+1]*m[c*4+1]+m[c*4+2]*m[c*4+2]));
    return {TransformPoint(m,s.center),s.radius*scale};
}

// Gribb-Hartmann planes (a,b,c,d), inside when a*x+b*y+c*z+d>=0, normalised.
struct Frustum { std::array<std::array<float,4>,6> planes{}; bool valid{}; };
[[nodiscard]] inline Frustum FrustumFromMatrix(const Mat4& m){
    Frustum f;const auto row=[&](unsigned r){return std::array<float,4>{m[r],m[4+r],m[8+r],m[12+r]};};
    const auto w=row(3),x=row(0),y=row(1),z=row(2);
    const auto combine=[&](const std::array<float,4>& a,const std::array<float,4>& b,float s){
        return std::array<float,4>{a[0]+s*b[0],a[1]+s*b[1],a[2]+s*b[2],a[3]+s*b[3]};};
    f.planes={combine(w,x,1),combine(w,x,-1),combine(w,y,1),combine(w,y,-1),z,combine(w,z,-1)};
    f.valid=true;
    for(auto& p:f.planes){
        const float n=std::sqrt(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]);
        if(!std::isfinite(n)||n<=0){f.valid=false;break;}
        for(auto& v:p)v/=n;
    }
    return f;
}
// Conservative: an invalid frustum or bounds is always visible.
[[nodiscard]] inline bool Visible(const Frustum& f,const Bounds& b){
    if(!f.valid||!b.valid())return true;
    for(const auto& p:f.planes){
        const Vec3 v{p[0]>=0?b.maximum[0]:b.minimum[0],p[1]>=0?b.maximum[1]:b.minimum[1],p[2]>=0?b.maximum[2]:b.minimum[2]};
        if(p[0]*v[0]+p[1]*v[1]+p[2]*v[2]+p[3]<0)return false;
    }
    return true;
}
[[nodiscard]] inline bool Visible(const Frustum& f,const Sphere& s){
    if(!f.valid||!s.valid())return true;
    for(const auto& p:f.planes)if(p[0]*s.center[0]+p[1]*s.center[1]+p[2]*s.center[2]+p[3]<-s.radius)return false;
    return true;
}

// Far detail: a run whose bounding sphere subtends less than this half-angle
// (about 1 px on Quest 3 at ~25 px/degree) is skipped.
inline constexpr float kMinimumAngularRadius=.0007F;
[[nodiscard]] inline bool Negligible(const Bounds& b,const Vec3& eye,float minimum_angular_radius=kMinimumAngularRadius){
    if(!b.valid()||minimum_angular_radius<=0)return false;
    const auto c=b.center();const float dx=c[0]-eye[0],dy=c[1]-eye[1],dz=c[2]-eye[2];
    const float d=std::sqrt(dx*dx+dy*dy+dz*dz),r=b.radius();
    return d>r&&r<d*minimum_angular_radius;
}

// ---- World chunks ---------------------------------------------------------
// Eye-relative sky: RestoreBroomSky (quest_broom_environment.inl, kBroomSkyFlag)
// moves the sky-zone vertices to sky-local coordinates near the scene origin and
// tags them with this bit; hogwarts.vert draws them at in_position+eye. Their
// cooked position says nothing about where they appear, so the frustum and
// sub-pixel tests must never see them. quest_scene.cpp static_asserts the
// value against kBroomSkyFlag and quest_perf_budget_tests looks for the bit in the shader.
inline constexpr std::uint32_t kEyeRelativeSkyFlag=0x08000000U;
// always: never culled (eye-relative sky); its bounds stay invalid.
struct WorldChunk { std::uint32_t first{},count{}; Bounds bounds; bool always{}; };
struct ChunkOptions { std::uint32_t max_triangles=384; float max_extent_m=8; };
// Cuts [0,vertex_count) in cook order (never reorders: mirrors, collision and
// lighting keep their indices). A chunk closes when it holds max_triangles or
// the next triangle would grow it past max_extent_m.
template<class Vertex>
[[nodiscard]] std::vector<WorldChunk> BuildWorldChunks(std::span<const Vertex> vertices,std::uint32_t vertex_count,const ChunkOptions& options={}){
    std::vector<WorldChunk> chunks;
    if(vertex_count>vertices.size()||vertex_count%3||!options.max_triangles)return chunks;
    WorldChunk open;
    for(std::uint32_t v=0;v<vertex_count;v+=3){
        Bounds triangle;for(unsigned i=0;i<3;++i)triangle.Add(Vec3{vertices[v+i].position[0],vertices[v+i].position[1],vertices[v+i].position[2]});
        Bounds grown=open.bounds;grown.Merge(triangle);
        if(open.count&&(open.count/3>=options.max_triangles||grown.extent()>options.max_extent_m)){
            chunks.push_back(open);open=WorldChunk{v,0,triangle};
        }else open.bounds=grown;
        open.count+=3;
    }
    if(open.count)chunks.push_back(open);
    return chunks;
}

// Spatial clusters for an indexed world draw: triangles bucketed by centroid
// into cell_m cubes, cells in Morton (Z-curve) order so neighbouring cells sit
// next to each other in the index buffer and merge into one draw; triangles in
// cook order inside a cell, at most max_triangles per chunk. Chunk first/count index `indices`,
// so the vertex buffer keeps its cooked order. Triangles inside a skip range
// (mirror surfaces, drawn by their own pass) are left out. Triangles with a
// vertex carrying kEyeRelativeSkyFlag (vertex types with polygon_flags) come
// first, in cook order, in `always` chunks that VisibleWorldRanges never culls.
struct ClusterOptions { float cell_m=8; std::uint32_t max_triangles=512; };
[[nodiscard]] constexpr std::uint64_t MortonKey(std::array<std::int32_t,3> cell){
    std::uint64_t key=0;
    for(unsigned bit=0;bit<21;++bit)for(unsigned a=0;a<3;++a)
        key|=std::uint64_t((std::uint32_t(cell[a]+(1<<20))>>bit)&1U)<<(bit*3+a);
    return key;
}
struct WorldClusters { std::vector<std::uint32_t> indices; std::vector<WorldChunk> chunks; };
template<class Vertex>
[[nodiscard]] WorldClusters BuildWorldClusters(std::span<const Vertex> vertices,std::uint32_t vertex_count,
    std::span<const std::pair<unsigned,unsigned>> skip={},const ClusterOptions& options={}){
    WorldClusters out;
    if(vertex_count>vertices.size()||vertex_count%3||!options.max_triangles||!(options.cell_m>0))return out;
    const auto point=[&](std::uint32_t i){return Vec3{vertices[i].position[0],vertices[i].position[1],vertices[i].position[2]};};
    const auto skipped=[&](std::uint32_t v){for(const auto& [s,n]:skip)if(v>=s&&v<s+n)return true;return false;};
    const auto eye_relative=[&](std::uint32_t v){
        if constexpr(requires(const Vertex& x){std::uint32_t(x.polygon_flags);}){
            for(unsigned k=0;k<3;++k)if(std::uint32_t(vertices[v+k].polygon_flags)&kEyeRelativeSkyFlag)return true;
        }
        return false;
    };
    std::vector<std::pair<std::uint64_t,std::uint32_t>> keyed;keyed.reserve(vertex_count/3);
    for(std::uint32_t v=0;v<vertex_count;v+=3){
        if(skipped(v))continue;
        if(eye_relative(v)){
            if(out.chunks.empty()||out.chunks.back().count/3>=options.max_triangles)
                out.chunks.push_back(WorldChunk{static_cast<std::uint32_t>(out.indices.size()),0,{},true});
            for(unsigned k=0;k<3;++k)out.indices.push_back(v+k);
            out.chunks.back().count+=3;
            continue;
        }
        std::array<std::int32_t,3> key{};
        for(unsigned a=0;a<3;++a){
            const float c=(point(v)[a]+point(v+1)[a]+point(v+2)[a])/3;
            key[a]=std::isfinite(c)?static_cast<std::int32_t>(std::clamp(std::floor(c/options.cell_m),-1e6F,1e6F)):0;
        }
        keyed.push_back({MortonKey(key),v});
    }
    std::ranges::stable_sort(keyed,{},[](const auto& k){return k.first;});
    out.indices.reserve(out.indices.size()+keyed.size()*3);
    for(std::size_t i=0;i<keyed.size();++i){
        const bool open_new=i==0||keyed[i].first!=keyed[i-1].first||out.chunks.back().count/3>=options.max_triangles;
        if(open_new)out.chunks.push_back(WorldChunk{static_cast<std::uint32_t>(out.indices.size()),0,{}});
        auto& c=out.chunks.back();
        for(unsigned k=0;k<3;++k){out.indices.push_back(keyed[i].second+k);c.bounds.Add(point(keyed[i].second+k));}
        c.count+=3;
    }
    return out;
}

struct DrawRange { std::uint32_t first{},count{}; };
inline constexpr std::size_t kMaximumWorldDraws=48;
struct CullStats { std::size_t chunks{},visible{},ranges{}; std::uint64_t vertices{}; };
// Visible chunks merged into at most max_ranges draws: adjacent runs join, and
// when there are still too many the smallest hidden gaps are drawn as well.
// `always` chunks (eye-relative sky) are drawn without a frustum or far test.
inline CullStats VisibleWorldRanges(std::span<const WorldChunk> chunks,const Frustum& frustum,const Vec3& eye,
    std::vector<DrawRange>& out,std::size_t max_ranges=kMaximumWorldDraws,float minimum_angular_radius=kMinimumAngularRadius){
    out.clear();CullStats stats;stats.chunks=chunks.size();
    for(const auto& c:chunks){
        if(!c.always&&(!Visible(frustum,c.bounds)||Negligible(c.bounds,eye,minimum_angular_radius)))continue;
        ++stats.visible;
        if(!out.empty()&&out.back().first+out.back().count==c.first)out.back().count+=c.count;
        else out.push_back({c.first,c.count});
    }
    if(max_ranges&&out.size()>max_ranges){
        std::vector<std::pair<std::uint32_t,std::size_t>> gaps;  // (gap vertices, index of the range after it)
        for(std::size_t i=1;i<out.size();++i)gaps.push_back({out[i].first-(out[i-1].first+out[i-1].count),i});
        const auto merges=out.size()-max_ranges;
        std::nth_element(gaps.begin(),gaps.begin()+std::ptrdiff_t(merges-1),gaps.end());
        std::vector<char> join(out.size(),0);
        for(std::size_t i=0;i<merges;++i)join[gaps[i].second]=1;
        std::vector<DrawRange> merged;
        for(std::size_t i=0;i<out.size();++i){
            if(join[i]&&!merged.empty())merged.back().count=out[i].first+out[i].count-merged.back().first;
            else merged.push_back(out[i]);
        }
        out=std::move(merged);
    }
    stats.ranges=out.size();
    for(const auto& r:out)stats.vertices+=r.count;
    return stats;
}
// Cuts the mirror skip ranges (first,count; sorted, non-overlapping) out of ranges.
inline void SubtractRanges(std::vector<DrawRange>& ranges,std::span<const std::pair<unsigned,unsigned>> skip){
    if(skip.empty())return;
    std::vector<DrawRange> out;
    for(const auto& r:ranges){
        std::uint32_t first=r.first;const std::uint32_t end=r.first+r.count;
        for(const auto& [s,n]:skip){
            const std::uint32_t se=s+n;
            if(se<=first||s>=end)continue;
            if(s>first)out.push_back({first,s-first});
            first=std::max(first,se);
        }
        if(first<end)out.push_back({first,end-first});
    }
    ranges=std::move(out);
}

// ---- Torch flames ---------------------------------------------------------
// TorchFire flames (scale >= .5, the candle split in quest_scene.cpp) within
// cull_m of the head, nearest first, at most cap. Indices into `positions`.
// The renderer passes the 250 m far plane and a cap above every row's torch
// count, so no retail torch is dropped: the saving is the batching (one draw
// instead of 10 per torch). The cap only bounds the batched buffer.
inline constexpr float kTorchCullMeters=250;
inline std::size_t SelectTorchFlames(std::span<const Vec3> positions,std::span<const float> scales,const Vec3& head,
    std::size_t cap,float cull_m,std::vector<std::uint32_t>& out){
    out.clear();if(positions.size()!=scales.size())return 0;
    std::vector<std::pair<float,std::uint32_t>> near;
    for(std::uint32_t i=0;i<positions.size();++i){
        if(scales[i]<.5F)continue;
        const float dx=positions[i][0]-head[0],dy=positions[i][1]-head[1],dz=positions[i][2]-head[2],d=dx*dx+dy*dy+dz*dz;
        if(d<=cull_m*cull_m)near.push_back({d,i});
    }
    const auto keep=std::min(cap,near.size());
    std::partial_sort(near.begin(),near.begin()+std::ptrdiff_t(keep),near.end());
    for(std::size_t i=0;i<keep;++i)out.push_back(near[i].second);
    std::ranges::sort(out);  // draw order stays the cooked order
    return near.size()-keep;  // dropped by the cap
}
inline constexpr std::uint32_t kTorchParticles=5,kTorchQuadsPerParticle=2,kTorchVerticesPerFlame=kTorchParticles*kTorchQuadsPerParticle*6;

// ---- Route sampling (simulator worst point) --------------------------------
// Points along the route every step_m (inclusive ends), so the evaluation sees
// the walk between two targets, not only the targets.
[[nodiscard]] inline std::vector<Vec3> SampleRoute(std::span<const Vec3> points,float step_m=4){
    std::vector<Vec3> out;
    for(std::size_t i=0;i<points.size();++i){
        if(i){
            const auto& a=points[i-1];const auto& b=points[i];
            const float dx=b[0]-a[0],dy=b[1]-a[1],dz=b[2]-a[2],d=std::sqrt(dx*dx+dy*dy+dz*dz);
            const auto n=step_m>0?static_cast<unsigned>(std::ceil(std::min(d/step_m,4096.0F))):0U;
            for(unsigned k=1;k<n;++k){const float t=float(k)/float(n);out.push_back({a[0]+dx*t,a[1]+dy*t,a[2]+dz*t});}
        }
        out.push_back(points[i]);
    }
    return out;
}

}  // namespace hpvr::quest::perf
