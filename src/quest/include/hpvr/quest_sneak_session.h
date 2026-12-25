#pragma once

// One sneak map in play: the cloak, the guards and the caught -> restart
// flow, behind a small interface the Android scene runtime can drive.
//
// Wiring:
// - MapEventGraph actor_trigger effects -> Session::OnActorTrigger(ref);
// - every gameplay frame -> Session::Advance(...) with the player's feet
//   position (uu), wand-aiming state, floor surface and a BSP sight trace;
// - SessionOutput.dispatch_tags -> MapEventGraph::Dispatch (patrol events);
// - SessionOutput.restart -> reload the last savepoint (map death flow).

#include "hpvr/quest_cloak.h"
#include "hpvr/quest_sneak_ai.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <locale>
#include <sstream>
#include <string>
#include <vector>

namespace hpvr::quest::sneak {

// Scene space used by A/quest_scene.cpp: metres, Y up, (x,y,z)=(uu.y,uu.z,-uu.x)*0.02.
inline constexpr float kMetersPerUnrealUnit=.02F;
inline std::array<float,3> ToSceneMeters(const Vec3& u){
    return {u[1]*kMetersPerUnrealUnit,u[2]*kMetersPerUnrealUnit,-u[0]*kMetersPerUnrealUnit};
}
inline Vec3 FromSceneMeters(const std::array<float,3>& m){
    return {-m[2]/kMetersPerUnrealUnit,m[0]/kMetersPerUnrealUnit,m[1]/kMetersPerUnrealUnit};
}

inline constexpr std::uint32_t kTakeAllBeansCost=25;
inline std::uint32_t TakeAllBeans(std::uint32_t beans){return beans>kTakeAllBeansCost?beans-kTakeAllBeansCost:0;}

struct PlayerInput {
    Vec3 position{};
    float radius=17,height=39;
    bool aiming=false;
    Surface surface=Surface::Unknown;
    bool in_cutscene=false;
};

struct SessionOutput {
    std::vector<std::string> dialogue_keys;  // Filch barks that exist in the bank
    std::vector<std::string> sounds;         // package.group.sound paths
    std::vector<std::string> dispatch_tags;  // PatrolPoint.EventToSend
    std::vector<int> detected_guards;        // VR "you were heard/seen" cue
    float opacity=1, hand_alpha=1;
    bool moving=false;
    bool freeze_player=false;                // caught: lock locomotion and casting
    int face_guard=-1;                       // caught: turn the player toward this guard
    bool restart=false;                      // reload the last save, sent once
    std::uint32_t take_beans=0;              // TakeAllBeansTrigger fired this many times
};

class Session {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census,std::string* error=nullptr){
        Session s;
        if(!s.world_.Load(census,error))return false;
        bool cloak=true;float opacity=.5F;
        for(const auto& a:census.actors){
            std::string cls=a.qualified_class_name;
            for(auto& c:cls)if(c>='A'&&c<='Z')c=static_cast<char>(c+32);
            if(cls!="hub4.invisibleharry")continue;
            for(const auto& p:a.serialized_properties){
                std::string n=p.name;for(auto& c:n)if(c>='A'&&c<='Z')c=static_cast<char>(c+32);
                if(n=="bhascloak"&&p.boolean_value_serialized)cloak=p.boolean_value;
                if((n=="invisiblevalue"||n=="opacity")&&p.value.size()==4){
                    std::uint32_t bits=0;for(unsigned i=0;i<4;++i)bits|=std::uint32_t(p.value[i])<<(8*i);
                    float v=0;static_assert(sizeof v==sizeof bits);std::memcpy(&v,&bits,4);
                    if(std::isfinite(v))(n=="opacity"?opacity:s.config_.invisible_value)=v;
                }
            }
            s.has_player_=true;break;
        }
        s.cloak_=cloak::Start(s.config_,cloak,opacity);
        *this=std::move(s);return true;
    }
    // Returns true when the reference belonged to a sneak receiver.
    bool OnActorTrigger(std::int32_t reference){
        switch(world_.Trigger(reference)){
        case TriggerResult::None:return false;
        case TriggerResult::CloakToggle:cloak::Toggle(cloak_);return true;
        case TriggerResult::TakeAllBeans:++pending_beans_;return true;
        case TriggerResult::GuardToggled:case TriggerResult::StationLured:return true;
        }
        return false;
    }
    SessionOutput Advance(float seconds,const PlayerInput& input,const SightFn& sight={},const MoveFn& move={},const RandomFn& random={}){
        SessionOutput out;
        const bool frozen=world_.caught();
        const auto frame=cloak::Advance(cloak_,config_,seconds,input.aiming&&!frozen,input.position);
        if(frame.cue==cloak::Cue::BecameInvisible)out.sounds.emplace_back(kCloakInvisibleSound);
        if(frame.cue==cloak::Cue::BecameVisible)out.sounds.emplace_back(kCloakVisibleSound);
        PlayerView view;view.position=input.position;view.radius=input.radius;view.height=input.height;
        view.opacity=frame.opacity;view.aiming=input.aiming;view.moving=frame.moving;view.surface=input.surface;
        view.in_cutscene=input.in_cutscene;
        std::vector<Event> events;
        world_.Advance(seconds,view,&events,sight,move,random);
        for(const auto& e:events)switch(e.kind){
        case EventKind::Bark:if(FilchKeyExists(e.key))out.dialogue_keys.push_back(e.key);break;
        case EventKind::Sound:out.sounds.push_back(e.key);break;
        case EventKind::PatrolEvent:out.dispatch_tags.push_back(e.key);break;
        case EventKind::Detected:out.detected_guards.push_back(e.guard);break;
        case EventKind::Caught:cloak::Reveal(cloak_);face_guard_=e.guard;break;
        case EventKind::Restart:out.restart=true;break;
        }
        out.opacity=cloak_.opacity;out.hand_alpha=cloak::HandAlpha(cloak_.opacity);out.moving=frame.moving;
        out.freeze_player=world_.caught()&&face_guard_>=0;out.face_guard=out.freeze_player?face_guard_:-1;
        out.take_beans=pending_beans_;pending_beans_=0;
        return out;
    }
    [[nodiscard]] const World& world() const { return world_; }
    [[nodiscard]] World& world() { return world_; }
    [[nodiscard]] const cloak::State& cloak() const { return cloak_; }
    [[nodiscard]] const cloak::Config& cloak_config() const { return config_; }
    [[nodiscard]] bool has_player() const { return has_player_; }

    // Checkpoint payload: cloak flag/opacity plus the guard state.
    [[nodiscard]] std::string Serialize() const {
        std::ostringstream o;o.imbue(std::locale::classic());o.precision(9);
        o<<"SNEAKSESSION 1 "<<cloak_.has_cloak<<' '<<cloak_.opacity<<'\n'<<world_.Serialize();
        return o.str();
    }
    bool Restore(std::string_view state){
        const auto line=state.find('\n');
        if(line==std::string_view::npos)return false;
        std::istringstream in{std::string(state.substr(0,line))};in.imbue(std::locale::classic());
        std::string magic;int version=0;bool has=false;float opacity=0;
        if(!(in>>magic>>version>>has>>opacity)||magic!="SNEAKSESSION"||version!=1||!std::isfinite(opacity))return false;
        World w=world_;
        if(!w.Restore(state.substr(line+1)))return false;
        world_=std::move(w);
        cloak_=cloak::Start(config_,has,opacity);face_guard_=-1;pending_beans_=0;
        return true;
    }

private:
    World world_;
    cloak::Config config_;
    cloak::State cloak_;
    int face_guard_=-1;
    std::uint32_t pending_beans_=0;
    bool has_player_=false;
};

} // namespace hpvr::quest::sneak
