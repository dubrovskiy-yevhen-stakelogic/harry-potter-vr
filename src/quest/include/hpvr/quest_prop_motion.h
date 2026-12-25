#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace hpvr::quest::props {
using Point=std::array<float,3>;
using EmissionPath=std::array<Point,17>;
inline Point Lerp(const Point& a,const Point& b,float fraction){
    Point result{};
    for(unsigned axis=0;axis<3;++axis)result[axis]=a[axis]+(b[axis]-a[axis])*fraction;
    return result;
}
// The point `phase` steps along the path (0..size-1).
inline Point SamplePath(const EmissionPath& path,float phase){
    const auto first=std::min(path.size()-1,static_cast<std::size_t>(phase));
    return Lerp(path[first],path[std::min(first+1,path.size()-1)],phase-float(first));
}
// Sweep returns a safe [0,1] fraction, already accounting for pickup radius.
// A blocked arc drops on the reachable side of the surface rather than letting
// an adjusted destination send the intermediate parabola through the same wall.
template<class Sweep,class Ground>
EmissionPath BuildEmissionPath(const Point& start,const Point& landing,Sweep&& sweep,Ground&& ground){
    EmissionPath result{};result[0]=start;
    bool falling=false;Point fall_start{},fall_end{};std::size_t fall_index=0;
    for(std::size_t index=1;index<result.size();++index){
        Point target{};
        if(falling){
            const float fraction=float(index-fall_index)/float(result.size()-1-fall_index);
            target=Lerp(fall_start,fall_end,fraction);
        }else{
            const float t=float(index)/float(result.size()-1);
            target=Lerp(start,landing,t);target[1]+=.6F*4*t*(1-t);
            // A landing below the start is reached as a falling body reaches it,
            // late in the flight (drop * t^2 instead of drop * t), so the pickup first clears the ledge it was
            // thrown from (bronzechest1 on its pillar dropped straight onto the pillar top).
            if(landing[1]<start[1])target[1]=start[1]+(landing[1]-start[1])*t*t+.6F*4*t*(1-t);
        }
        float fraction=sweep(result[index-1],target);
        if(!std::isfinite(fraction))fraction=0;
        fraction=std::clamp(fraction,0.0F,1.0F);
        result[index]=Lerp(result[index-1],target,fraction);
        if(!falling&&fraction<1){
            falling=true;fall_start=result[index];fall_end=ground(fall_start);fall_index=index;
            // Keep settling vertical, even if a caller's broad-phase floor query
            // suggests a point on the other side of the blocking surface.
            fall_end[0]=fall_start[0];fall_end[2]=fall_start[2];
            if(!std::isfinite(fall_end[1])||fall_end[1]>fall_start[1])fall_end[1]=fall_start[1];
        }
    }
    // Retail Jellybean is PHYS_Falling, and HitWall only mirrors and halves its velocity, so a wall
    // never holds it: it always goes on down to the floor. An arc that meets the wall on its very last step had no step
    // left to fall in and stayed up there. Fly the same arc in fewer steps and fall in the ones that are left.
    constexpr std::size_t kLeast=2;
    const std::size_t contact=result.size()-1-kLeast;
    if(falling&&fall_index==result.size()-1&&fall_end[1]<fall_start[1]){
        const auto arc=result;
        for(std::size_t index=1;index<=contact;++index)
            result[index]=SamplePath(arc,float(index*fall_index)/float(contact));
        for(std::size_t index=contact+1;index<result.size();++index){
            const auto target=Lerp(fall_start,fall_end,float(index-contact)/float(kLeast));
            const float fraction=sweep(result[index-1],target);
            result[index]=Lerp(result[index-1],target,std::isfinite(fraction)?std::clamp(fraction,0.0F,1.0F):0);
        }
    }
    return result;
}
inline Point SampleEmissionPath(const EmissionPath& path,float elapsed){
    if(!std::isfinite(elapsed))elapsed=0;
    const float phase=std::clamp(elapsed,0.0F,1.0F)*float(path.size()-1);
    return SamplePath(path,phase);
}
} // namespace hpvr::quest::props
