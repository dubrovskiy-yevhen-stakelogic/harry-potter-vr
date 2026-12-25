#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace hpvr::quest {
struct OriginalSpellParticle {
    std::array<float,3> center{};
    std::array<float,4> color{1,1,1,1};
    float size=0,rotation=0;
};
// One spell's fly-trail and impact emitters, from the player's HPParticle defaults. Colors are
// read R,G,B (the repo's Flip_fly interpretation).
struct OriginalSpellStyle {
    float flight_mps=12;                 // Projectile Speed in metres per second.
    float fly_life=1,fly_life_range=0;   // Seconds.
    float fly_size=4,fly_size_range=9,fly_end_scale=7,fly_end_scale_range=0;
    float fly_speed_mps=1.5F,fly_damping=1;
    unsigned hit_count=50;
    float hit_rate=500,hit_life=1,hit_life_range=1;
    float hit_size=15,hit_size_range=5,hit_end_scale=5,hit_end_scale_range=0;
    float hit_speed_mps=16,hit_damping=7,hit_rise_mps2=0;
    std::array<float,3> end_color{1,.0157F,.0431F};
};
// Flip_fly / Flip_hit: 600 uu/s, white to (255,4,11).
inline constexpr OriginalSpellStyle kFlipendoSpellStyle{};
// Incend_fly / Incend_hit: 500 uu/s, Les_BlueSmoke, white to (30,0,255) in
// flight and (41,4,255) on impact. Fly 80/s, life 1+1 s, size 3+6, end scale
// 5+8, speed 25 uu/s; hit 500/s max 100, speed 500 uu/s, damping 10, life
// 1+1 s, size 15+5 shrinking to 0+4, Gravity -0.5 (the smoke rises).
inline constexpr OriginalSpellStyle kIncendioSpellStyle{
    10,1,1,3,6,5,8,.5F,1,
    100,500,1,1,15,5,0,4,10,10,.5F,
    {.1176F,0,1}};
inline constexpr std::size_t kMaximumOriginalSpellParticles=128+100;

// Fixed seeds and bounded counts give identical geometry in both eyes.
// The default style reproduces the original Flipendo output exactly.
inline std::vector<OriginalSpellParticle> BuildOriginalSpellParticles(
    const std::array<float,3>& origin,const std::array<float,3>& direction,
    float elapsed,float flight_duration,bool impact,std::uint64_t serial,
    const OriginalSpellStyle& style=kFlipendoSpellStyle){
    const unsigned hits=std::min(style.hit_count,100U);
    std::vector<OriginalSpellParticle> out;out.reserve(128+hits);
    if(!std::isfinite(elapsed)||!std::isfinite(flight_duration)||elapsed<0||flight_duration<0||elapsed>3600||flight_duration>3600)return out;
    for(unsigned axis=0;axis<3;++axis)if(!std::isfinite(origin[axis])||!std::isfinite(direction[axis])||std::abs(origin[axis])>1.0e6F||std::abs(direction[axis])>1.01F)return out;
    const auto random=[&](unsigned index,unsigned salt){
        std::uint32_t n=index*747796405U+salt*2891336453U+static_cast<std::uint32_t>(serial);
        n=((n>>((n>>28U)+4U))^n)*277803737U;n=(n>>22U)^n;
        return float(n&0xffffffU)/16777216.0F;
    };
    const auto emit=[&](unsigned id,float age,float life,float born,bool hit){
        if(age<0||age>=life)return;
        const float z=random(id,7)*2-1,angle=random(id,8)*6.283185307F;
        const float radius=std::sqrt(std::max(0.0F,1-z*z));
        const std::array<float,3> velocity{radius*std::cos(angle),z,radius*std::sin(angle)};
        const float damping=hit?style.hit_damping:style.fly_damping,speed=hit?style.hit_speed_mps:style.fly_speed_mps;
        const float travel=speed*(1-std::exp(-damping*age))/damping;
        OriginalSpellParticle p;
        for(unsigned axis=0;axis<3;++axis)p.center[axis]=origin[axis]+direction[axis]*style.flight_mps*born+velocity[axis]*travel;
        if(hit)p.center[1]+=.5F*style.hit_rise_mps2*age*age;
        const float phase=age/life;
        const float start=(hit?style.hit_size:style.fly_size)+(hit?style.hit_size_range:style.fly_size_range)*random(id,2);
        const float end=hit?style.hit_end_scale+style.hit_end_scale_range*random(id,6):
            style.fly_end_scale+style.fly_end_scale_range*random(id,6);
        p.size=.02F*start*(1+(end-1)*phase);
        const float brightness=1.0F-.52F*random(id,3);
        const auto& e=style.end_color;
        p.color={brightness*(1-phase)+e[0]*phase,brightness*(1-phase)+e[1]*phase,
            brightness*(1-phase)+e[2]*phase,std::min(1.0F,age/.1F)*(1-phase)};
        p.rotation=random(id,4)*6.283185307F+age*(-3+6*random(id,5));
        out.push_back(p);
    };
    const int last=static_cast<int>(std::floor(std::min(elapsed,flight_duration)*100));
    for(int i=std::max(0,last-127);i<=last&&out.size()<128;++i){
        const float born=float(i)/100;
        emit(static_cast<unsigned>(i),elapsed-born,style.fly_life+style.fly_life_range*random(static_cast<unsigned>(i),12),born,false);
    }
    if(impact)for(unsigned i=0;i<hits;++i){
        const float age=elapsed-flight_duration-float(i)/style.hit_rate;
        emit(10000+i,age,style.hit_life+style.hit_life_range*random(i,11),flight_duration,true);
    }
    return out;
}
} // namespace hpvr::quest
