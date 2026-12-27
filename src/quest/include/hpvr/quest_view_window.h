#pragma once
// What one eye sees through a flat opening: the screen rectangle of the opening
// (sky windows, mirror glass) and the frustum behind it, reflected for a mirror.
// Pure and host-tested (quest_view_window_tests.cpp). Every test here is
// conservative: rounding may keep something hidden, never drop something visible.
#include "hpvr/quest_perf_budget.h"

namespace hpvr::quest::view_window {

using perf::Bounds;
using perf::DrawRange;
using perf::Mat4;
using perf::Sphere;
using perf::Vec3;
using Triangle=std::array<Vec3,3>;

// Normalised device coordinates, y up; empty until something is added.
struct Rect {
    float x0=1,y0=1,x1=-1,y1=-1;
    [[nodiscard]] bool empty() const{return x1<=x0||y1<=y0;}
    void Merge(const Rect& r){if(!r.empty()){x0=std::min(x0,r.x0);y0=std::min(y0,r.y0);x1=std::max(x1,r.x1);y1=std::max(y1,r.y1);}}
    [[nodiscard]] Rect Cut(const Rect& r) const{return {std::max(x0,r.x0),std::max(y0,r.y0),std::min(x1,r.x1),std::min(y1,r.y1)};}
};

// Bounds of the visible part of a triangle; empty when it is wholly outside the view volume.
[[nodiscard]] inline Rect TriangleRect(const Mat4& m,const Triangle& triangle){
    constexpr float kSlack=1e-4F;  // a little outside every plane: edges on the border stay in
    std::array<std::array<float,4>,16> polygon{},next{};  // 9 corners at most, more only by rounding
    std::size_t count=3;
    const auto side=[](unsigned plane,const std::array<float,4>& p){
        const float w=p[3]*(1+kSlack);
        switch(plane){
            case 0:return p[2]+kSlack;  // near first: what is left has a positive w
            case 1:return w-p[2]+kSlack;
            case 2:return w+p[0];
            case 3:return w-p[0];
            case 4:return w+p[1];
            default:return w-p[1];
        }
    };
    // Most triangles lie wholly inside or wholly outside one plane: no clipping for them.
    unsigned outside_any=0,outside_all=63;
    for(unsigned i=0;i<3;++i){
        for(unsigned r=0;r<4;++r)polygon[i][r]=m[r]*triangle[i][0]+m[4+r]*triangle[i][1]+m[8+r]*triangle[i][2]+m[12+r];
        unsigned outside=0;
        for(unsigned plane=0;plane<6;++plane)outside|=unsigned(!(side(plane,polygon[i])>=0))<<plane;
        outside_any|=outside;outside_all&=outside;
    }
    if(outside_all)return {};
    for(unsigned plane=0;plane<6&&count;++plane){
        if(!(outside_any>>plane&1U))continue;
        std::size_t kept=0;
        if(count*2>next.size())return {-1,-1,1,1};
        for(std::size_t i=0;i<count;++i){
            const auto& a=polygon[i];const auto& b=polygon[(i+1)%count];
            const float da=side(plane,a),db=side(plane,b);
            if(da>=0)next[kept++]=a;
            if((da>=0)!=(db>=0)){
                const float t=da/(da-db);
                for(unsigned r=0;r<4;++r)next[kept][r]=a[r]+t*(b[r]-a[r]);
                ++kept;
            }
        }
        polygon=next;count=kept;
    }
    Rect rect;
    if(!count)return rect;
    // Sub-pixel slivers still count, so the empty test must not see a zero-width rectangle.
    constexpr float kGrow=2e-4F;
    for(std::size_t i=0;i<count;++i){
        const float w=polygon[i][3];
        if(!(w>1e-6F))return {-1,-1,1,1};
        const float x=polygon[i][0]/w,y=polygon[i][1]/w;
        rect.x0=std::min(rect.x0,x-kGrow);rect.x1=std::max(rect.x1,x+kGrow);
        rect.y0=std::min(rect.y0,y-kGrow);rect.y1=std::max(rect.y1,y+kGrow);
    }
    return rect.Cut({-1,-1,1,1});
}
[[nodiscard]] inline Rect TrianglesRect(const Mat4& m,std::span<const Triangle> triangles){
    Rect rect;
    for(const auto& triangle:triangles)rect.Merge(TriangleRect(m,triangle));
    return rect;
}

// Around everything inside the box; the whole eye when a corner is not in front of the near plane.
[[nodiscard]] inline Rect BoundsRect(const Mat4& m,const Bounds& b){
    constexpr float kGrow=2e-4F;
    if(!b.valid())return {-1,-1,1,1};
    Rect rect;
    for(unsigned corner=0;corner<8;++corner){
        std::array<float,4> p{};
        for(unsigned r=0;r<4;++r){p[r]=m[12+r];for(unsigned a=0;a<3;++a)p[r]+=m[a*4+r]*((corner&(1U<<a))?b.maximum[a]:b.minimum[a]);}
        if(!(p[3]>1e-3F)||!(p[2]>=0))return {-1,-1,1,1};
        const float x=p[0]/p[3],y=p[1]/p[3];
        rect.x0=std::min(rect.x0,x-kGrow);rect.x1=std::max(rect.x1,x+kGrow);
        rect.y0=std::min(rect.y0,y-kGrow);rect.y1=std::max(rect.y1,y+kGrow);
    }
    return rect.Cut({-1,-1,1,1});
}

// Pixels [x0,x1) x [y0,y1), y down, as a scissor wants them.
struct Pixels {
    int x0=0,y0=0,x1=0,y1=0;
    [[nodiscard]] bool empty() const{return x1<=x0||y1<=y0;}
    [[nodiscard]] long long area() const{return empty()?0:static_cast<long long>(x1-x0)*(y1-y0);}
    [[nodiscard]] bool overlaps(const Pixels& p) const{return x0<p.x1&&p.x0<x1&&y0<p.y1&&p.y0<y1;}
    [[nodiscard]] Pixels Join(const Pixels& p) const{return {std::min(x0,p.x0),std::min(y0,p.y0),std::max(x1,p.x1),std::max(y1,p.y1)};}
};
[[nodiscard]] inline Pixels ToPixels(const Rect& r,unsigned width,unsigned height,int margin){
    if(r.empty())return {};
    const auto at=[](float v,unsigned size,int extra){return std::clamp(static_cast<int>(std::floor(v*float(size)))+extra,0,static_cast<int>(size));};
    return {at((r.x0+1)*.5F,width,-margin),at((1-r.y1)*.5F,height,-margin),
        at((r.x1+1)*.5F,width,margin+1),at((1-r.y0)*.5F,height,margin+1)};
}

// Few rectangles that cover every opening and never overlap (blended layers must hit a pixel once).
class PixelSet {
public:
    static constexpr std::size_t kMaximum=4;
    void Add(Pixels p){
        if(p.empty())return;
        for(;;){
            std::size_t join=count_;
            for(std::size_t i=0;i<count_&&join==count_;++i)if(rects_[i].overlaps(p))join=i;
            if(join==count_&&count_==kMaximum){
                long long best=0;
                for(std::size_t i=0;i<count_;++i){
                    const long long growth=rects_[i].Join(p).area()-rects_[i].area();
                    if(join==count_||growth<best){join=i;best=growth;}
                }
            }
            if(join==count_)break;
            p=rects_[join].Join(p);rects_[join]=rects_[--count_];
        }
        rects_[count_++]=p;
    }
    [[nodiscard]] bool Covers(const Pixels& p) const{
        for(const auto& r:view())if(r.x0<=p.x0&&r.y0<=p.y0&&r.x1>=p.x1&&r.y1>=p.y1)return true;
        return false;
    }
    [[nodiscard]] std::span<const Pixels> view() const{return {rects_.data(),count_};}
private:
    std::array<Pixels,kMaximum> rects_{};
    std::size_t count_=0;
};

// ---- Mirror ----------------------------------------------------------------
// The volume that can reach the glass by reflection: the eye frustum cut to the
// glass rectangle, mirrored in the glass plane, and only the room side of that
// plane (mirror_capture.frag discards the other side).
struct MirrorView { std::array<std::array<float,4>,7> planes{}; bool valid=false; };
// `plane`: n.p+d, n of unit length and turned to the eye. `cut`: the scissor rectangle.
[[nodiscard]] inline MirrorView MirrorViewOf(const Mat4& m,const std::array<float,4>& plane,const Rect& cut){
    constexpr float kSlackMeters=.01F;
    MirrorView view;
    const auto row=[&](unsigned r){return std::array<float,4>{m[r],m[4+r],m[8+r],m[12+r]};};
    const auto x=row(0),y=row(1),z=row(2),w=row(3);
    const auto mix=[](const std::array<float,4>& a,float s,const std::array<float,4>& b,float t){
        std::array<float,4> r{};for(unsigned i=0;i<4;++i)r[i]=s*a[i]+t*b[i];return r;};
    view.planes={mix(x,1,w,-cut.x0),mix(x,-1,w,cut.x1),mix(y,1,w,-cut.y0),mix(y,-1,w,cut.y1),z,mix(w,1,z,-1),plane};
    view.valid=true;
    for(std::size_t i=0;i<view.planes.size();++i){
        auto& p=view.planes[i];
        if(i<6){  // the volume of p' = p-2(n.p+d)n
            const float along=2*(p[0]*plane[0]+p[1]*plane[1]+p[2]*plane[2]);
            for(unsigned a=0;a<3;++a)p[a]-=along*plane[a];
            p[3]-=along*plane[3];
        }
        const float length=std::sqrt(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]);
        if(!std::isfinite(length)||length<=0){view.valid=false;break;}
        for(auto& v:p)v/=length;
        p[3]+=kSlackMeters;
    }
    return view;
}
// The same volume for geometry that is drawn moved by `offset`.
[[nodiscard]] inline MirrorView Moved(MirrorView view,const Vec3& offset){
    for(auto& p:view.planes)p[3]+=p[0]*offset[0]+p[1]*offset[1]+p[2]*offset[2];
    return view;
}
[[nodiscard]] inline bool Visible(const MirrorView& view,const Bounds& b){
    if(!view.valid||!b.valid())return true;
    for(const auto& p:view.planes)
        if(p[0]*(p[0]>=0?b.maximum[0]:b.minimum[0])+p[1]*(p[1]>=0?b.maximum[1]:b.minimum[1])+
           p[2]*(p[2]>=0?b.maximum[2]:b.minimum[2])+p[3]<0)return false;
    return true;
}
[[nodiscard]] inline bool Visible(const MirrorView& view,const Sphere& s){
    if(!view.valid||!s.valid())return true;
    for(const auto& p:view.planes)if(p[0]*s.center[0]+p[1]*s.center[1]+p[2]*s.center[2]+p[3]<-s.radius)return false;
    return true;
}

// Static world as the capture needs it; whoever owns the index buffer fills the list.
struct Cluster { Bounds bounds; std::uint32_t first=0,count=0; };
// Visible index ranges; neighbours join, and so do runs with only a short hidden gap between them.
inline void VisibleClusters(std::span<const Cluster> clusters,const MirrorView& view,std::vector<DrawRange>& out,std::uint32_t join_gap=192){
    out.clear();
    for(const auto& c:clusters){
        if(!c.count||!Visible(view,c.bounds))continue;
        if(!out.empty()&&out.back().first+out.back().count<=c.first&&c.first-(out.back().first+out.back().count)<=join_gap)
            out.back().count=c.first+c.count-out.back().first;
        else out.push_back({c.first,c.count});
    }
}

}  // namespace hpvr::quest::view_window
