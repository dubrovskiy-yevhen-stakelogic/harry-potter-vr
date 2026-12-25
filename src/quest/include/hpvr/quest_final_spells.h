#pragma once

// Voldemort/Quirrell projectiles for Lev5_Final: spellVoldemortStraight
// (launched at 575 u/s, then baseSpell.Flying accelerates it 1000 u/s^2 up to
// Projectile.MaxSpeed; 10 damage, optional seeking) and spellVoldemortTracking
// (250 u/s, 15 damage, turns 6x/s toward Harry, explodes after 3 s).
#include "hpvr/quest_final_common.h"

namespace hpvr::quest::finale {

enum class VoldSpellKind : std::uint8_t {Straight,Tracking};

struct VoldSpell {
    VoldSpellKind kind=VoldSpellKind::Straight;
    Vec3 position{},velocity{},initial_dir{};
    Vec3 acceleration{};              // Projectile.Acceleration (straight bolts only)
    float speed=575,age=0,seek_timer=0,lifespan=10;
    float max_speed=2000;             // Projectile.MaxSpeed (inherited, 0 = no limit)
    int yaw=0,pitch=0;               // tracking spells steer a rotator
    unsigned damage=10;
    bool from_boss=true;              // Instigator==caster; cleared by the mirror
    bool seeks_harry=false;           // baseSpell.target = Harry
    bool alive=true;
    std::uint32_t serial=0;           // stable id of its fly particles
};

struct VoldSpellStep {
    bool exploded=false;              // tracking spell timer burst (HurtRadius)
    bool expired=false;
};

inline constexpr float kStraightSpeed=575,kTrackingSpeed=250;
inline constexpr unsigned kStraightDamage=10,kTrackingDamage=15;
inline constexpr float kSpellRadius=15,kTrackingFuse=3,kTrackingBurstRadius=75;
// baseSpell.Flying.BeginState: Acceleration = vector(Rotation)*1000. Neither
// spellVoldemortStraight nor baseSpell overrides MaxSpeed, so the stock UE1
// Projectile default (2000) caps it. baseSpell.Timer: 25*SeekingDir.
inline constexpr float kFlyingAcceleration=1000,kSeekAcceleration=25,kProjectileMaxSpeed=2000;

inline VoldSpell CastStraight(const Vec3& from,const Vec3& direction,bool seek){
    VoldSpell s;s.position=from;s.initial_dir=Normal(direction);s.velocity=Scale(s.initial_dir,kStraightSpeed);
    s.acceleration=Scale(s.initial_dir,kFlyingAcceleration);s.max_speed=kProjectileMaxSpeed;
    s.seeks_harry=seek;return s;
}
inline VoldSpell CastTracking(const Vec3& from,int yaw,int pitch){
    VoldSpell s;s.kind=VoldSpellKind::Tracking;s.speed=kTrackingSpeed;s.damage=kTrackingDamage;
    s.position=from;s.yaw=WrapYaw(yaw);s.pitch=pitch;s.lifespan=kTrackingFuse;
    s.velocity=Scale(RotateByRotator({1,0,0},pitch,s.yaw,0),kTrackingSpeed);s.initial_dir=Normal(s.velocity);
    return s;
}

// AdjustAimLookAhead: the unit direction that intercepts a target moving at a
// constant velocity, or the target's heading when no real solution exists.
inline Vec3 AimLookAhead(const Vec3& target,const Vec3& target_velocity,const Vec3& from,float projectile_speed){
    const float vs=Length(target_velocity);
    if(vs==0)return Normal(Sub(target,from));
    const Vec3 sn=Scale(target_velocity,1/vs),ps=Sub(target,from);
    const float pslen=Length(ps);if(pslen<=0)return sn;
    const Vec3 psn=Scale(ps,1/pslen);
    const float a=projectile_speed*projectile_speed-vs*vs,b=2*pslen*vs*Dot(sn,Scale(psn,-1)),c=-pslen*pslen;
    float t=b*b-4*a*c;
    if(t<0||a==0)return sn;
    t=(-b+std::sqrt(t))/2/a;
    if(t==0)return sn;
    return Scale(Add(ps,Scale(sn,vs*t)),1/(projectile_speed*t));
}

inline int NormalizeDelta(int delta){delta=WrapYaw(delta);return delta>32767?delta-kFullTurn:delta;}

inline VoldSpellStep AdvanceSpell(VoldSpell& s,float dt,const Vec3& harry_centre){
    VoldSpellStep out;
    if(!s.alive||!std::isfinite(dt)||dt<=0)return out;
    s.age+=dt;
    if(s.kind==VoldSpellKind::Tracking){
        const Vec3 to=Sub(harry_centre,s.position);
        const int want_yaw=YawOf(to);
        const int want_pitch=static_cast<int>(std::lround(std::atan2(to[2],Length2d(to))*kFullTurn/(2*kPi)));
        s.yaw=WrapYaw(s.yaw+static_cast<int>(std::lround(NormalizeDelta(want_yaw-s.yaw)*dt*6)));
        s.pitch=s.pitch+static_cast<int>(std::lround(NormalizeDelta(want_pitch-s.pitch)*dt*6));
        s.velocity=Scale(RotateByRotator({1,0,0},s.pitch,s.yaw,0),s.speed);
    }else if(s.seeks_harry){
        // baseSpell seeks on a fixed 0.1 s timer while the target stays in the
        // launch hemisphere; refresh-rate independent by construction.
        s.seek_timer+=dt;
        while(s.seek_timer>=.1F){
            s.seek_timer-=.1F;
            const Vec3 seek=Normal(Sub(harry_centre,s.position));
            if(Dot(seek,s.initial_dir)>0){
                const float m=Length(s.velocity);
                const Vec3 dir=Normal(Add(Scale(seek,.5F*m),s.velocity));
                s.velocity=Scale(dir,m);s.acceleration=Scale(dir,kSeekAcceleration);
            }
        }
    }
    if(s.kind==VoldSpellKind::Straight&&(s.acceleration[0]!=0||s.acceleration[1]!=0||s.acceleration[2]!=0)){
        // PHYS_Projectile: Velocity += Acceleration*dt, bounded by MaxSpeed.
        s.velocity=Add(s.velocity,Scale(s.acceleration,dt));
        const float v=Length(s.velocity);
        if(s.max_speed>0&&v>s.max_speed)s.velocity=Scale(s.velocity,s.max_speed/v);
    }
    s.position=Add(s.position,Scale(s.velocity,dt));
    if(s.age>=s.lifespan){
        s.alive=false;
        if(s.kind==VoldSpellKind::Tracking)out.exploded=true;else out.expired=true;
    }
    return out;
}

// Tracking burst falloff as HurtRadius: damage scaled by distance to centre.
inline unsigned BurstDamage(const VoldSpell& s,const Vec3& harry_centre,float harry_radius){
    const float d=Length(Sub(harry_centre,s.position));
    if(d>=kTrackingBurstRadius+harry_radius)return 0;
    const float scale=1-std::max(0.F,d-harry_radius)/kTrackingBurstRadius;  // UE1 HurtRadius damage scale
    return static_cast<unsigned>(std::lround(static_cast<float>(s.damage)*std::clamp(scale,0.F,1.F)));
}

} // namespace hpvr::quest::finale
