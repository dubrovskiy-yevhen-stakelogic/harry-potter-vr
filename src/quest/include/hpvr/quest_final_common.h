#pragma once

// Shared math for the Lev5_Final finale controllers. Everything here works in
// the owned map's Unreal frame (units, 65536 rotation units per turn) so the
// controllers can be checked against authored values; the scene converts.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace hpvr::quest::finale {

using Vec3=std::array<float,3>;
inline constexpr float kPi=3.14159265358979F;
inline constexpr int kFullTurn=65536;

inline Vec3 Add(const Vec3& a,const Vec3& b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
inline Vec3 Sub(const Vec3& a,const Vec3& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
inline Vec3 Scale(const Vec3& a,float s){return {a[0]*s,a[1]*s,a[2]*s};}
inline float Dot(const Vec3& a,const Vec3& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline float Length(const Vec3& a){return std::sqrt(Dot(a,a));}
inline float Length2d(const Vec3& a){return std::sqrt(a[0]*a[0]+a[1]*a[1]);}
inline Vec3 Normal(const Vec3& a){const float l=Length(a);return l>1e-6F?Scale(a,1/l):Vec3{};}
inline bool Finite(const Vec3& a){return std::isfinite(a[0])&&std::isfinite(a[1])&&std::isfinite(a[2]);}
inline Vec3 Flat(Vec3 a){a[2]=0;return a;}

inline int WrapYaw(std::int64_t yaw){return static_cast<int>(((yaw%kFullTurn)+kFullTurn)%kFullTurn);}
inline float YawRadians(int yaw){return static_cast<float>(yaw)*2*kPi/kFullTurn;}
// rotator(v).yaw for a planar direction, wrapped to 0..65535.
inline int YawOf(const Vec3& v){
    return WrapYaw(static_cast<std::int64_t>(std::lround(std::atan2(v[1],v[0])*kFullTurn/(2*kPi))));
}
inline Vec3 YawVector(int yaw){const float r=YawRadians(yaw);return {std::cos(r),std::sin(r),0};}

// Unreal "v >> R": rotate a local vector by a (pitch,yaw,roll) rotator.
inline Vec3 RotateByRotator(const Vec3& v,int pitch,int yaw,int roll){
    const float sp=std::sin(YawRadians(pitch)),cp=std::cos(YawRadians(pitch));
    const float sy=std::sin(YawRadians(yaw)),cy=std::cos(YawRadians(yaw));
    const float sr=std::sin(YawRadians(roll)),cr=std::cos(YawRadians(roll));
    const Vec3 x{cp*cy,cp*sy,sp};
    const Vec3 y{sr*sp*cy-cr*sy,sr*sp*sy+cr*cy,-sr*cp};
    const Vec3 z{-(cr*sp*cy+sr*sy),-(cr*sp*sy-sr*cy),cr*cp};
    return Add(Add(Scale(x,v[0]),Scale(y,v[1])),Scale(z,v[2]));
}

// MirrorVectorByNormal: reflect a velocity off a plane with unit normal n.
inline Vec3 MirrorByNormal(const Vec3& v,const Vec3& n){return Sub(v,Scale(n,2*Dot(v,n)));}

// Deterministic replacement for FRand/Rand so every controller is testable.
struct Rng {
    std::uint32_t state=0x9e3779b9U;
    std::uint32_t Next(){state^=state<<13U;state^=state>>17U;state^=state<<5U;return state;}
    float Frand(){return static_cast<float>(Next()>>8U)/16777216.F;}
    int Rand(int n){return n<=0?0:static_cast<int>(Next()%static_cast<std::uint32_t>(n));}
    float Range(float lo,float hi){return lo+(hi-lo)*Frand();}
};

// Vertical cylinder test used for spell contacts (collision radius/height in
// units, centred on the actor location as in UE1).
inline bool InsideCylinder(const Vec3& p,const Vec3& centre,float radius,float half_height){
    const float dx=p[0]-centre[0],dy=p[1]-centre[1];
    return dx*dx+dy*dy<=radius*radius&&std::abs(p[2]-centre[2])<=half_height;
}
// Closest approach of a moving sphere (segment a->b, radius r) to a cylinder.
inline bool SegmentHitsCylinder(const Vec3& a,const Vec3& b,float r,const Vec3& centre,float radius,float half_height){
    const Vec3 d=Sub(b,a);const float len2=d[0]*d[0]+d[1]*d[1];
    float t=0;
    if(len2>1e-6F)t=std::clamp(((centre[0]-a[0])*d[0]+(centre[1]-a[1])*d[1])/len2,0.F,1.F);
    const Vec3 p=Add(a,Scale(d,t));
    return InsideCylinder(p,centre,radius+r,half_height+r);
}

} // namespace hpvr::quest::finale
