// Lev2_Fire2 (Forest Edge) creature runtime. Configuration is read from the owned level; the
// controllers live in the portable hpvr/quest_{spiky_bush,doxie,fire_crab,roll_log,pain_zone}.h
// headers. The challenge runtime drives this on map 11.
struct Fire2Bush {
    std::int32_t actor=0;
    spiky_bush::Bush state;
    spiky_bush::Config config;
    float draw_scale=spiky_bush::kDefaultDrawScale,radius=spiky_bush::kDefaultCollisionRadius;
    bool pending_volley=false;
    bool hidden=false;  // withered without a cooked 'wither' clip: the draw is hidden
};
struct Fire2Doxie {std::int32_t actor=0;std::string tag;doxie::Doxie state;doxie::Config config;};
struct Fire2Crab {std::int32_t actor=0;fire_crab::Crab state;fire_crab::Config config;};
struct Fire2Log {std::int32_t actor=0;roll_log::Log state;roll_log::Route route;};
// HarryPotter.pig auto state 'pause': loopanim breath, sleep 2+FRand*3,
// playanim lookup + FinishAnim, then FRand>=.5 -> pig_squeal1. Cosmetic: not banked.
struct Fire2Pig {std::int32_t actor=0;float timer=0,elapsed=0,lookup=.8F;bool looking=false;std::uint32_t seed=1;};
inline float Fire2PigRandom(Fire2Pig& p){p.seed=p.seed*1103515245U+12345U;return float((p.seed>>8)&0xffffU)/65536.F;}
struct Fire2Runtime {
    std::vector<Fire2Bush> bushes;
    std::vector<Fire2Doxie> doxies;
    std::vector<Fire2Crab> crabs;
    std::vector<Fire2Log> logs;
    std::vector<Fire2Pig> pigs;
    std::vector<std::pair<std::int32_t,std::string>> idles;  // baseChar idleAnimName loops (H2Hagrid lookaround)
    std::vector<creature_projectile::Projectile> shots;
    pain_zone::Timer pain;
    std::vector<std::pair<std::string,std::array<float,3>>> sounds;
    std::vector<std::int32_t> sound_actors;  // emitter of sounds[i] (effect-mixer source)
    bool loaded=false;
    // Shot ids and this step's shot deaths for gameplay_visuals (drained by the visuals tick).
    struct ShotEnd{std::uint32_t id=0;std::array<float,3> position{};bool spike=false,touched=false;};
    std::vector<ShotEnd> shot_ends;
    std::uint32_t next_shot_id=1;
};
struct Fire2Tick {unsigned damage=0,zone_damage=0;};
// Grounds counts of the campaign row (12 snails, 10 tentacula,
// no merchant); LoadGroundsMetadata is called with require_opening_scene=false.
inline constexpr QuestMapCensusCounts kFire2GroundsExpectations=FindQuestMap(fire2::kMapId)->counts;
// Scene-space zone pain lookup (nullptr disables zone pain and crab deaths).
using Fire2PainAt=std::function<pain_zone::Zone(const std::array<float,3>&)>;

namespace fire2_detail {
inline float Clip(const CharacterDraw& a,const char* name,float fallback){
    const auto c=a.clips.find(name);return c==a.clips.end()||!std::isfinite(c->second.duration)||c->second.duration<=0?fallback:c->second.duration;
}
inline std::array<float,3> Position(const CharacterDraw& a){return AddVector(a.base_origin,a.cutscene_offset);}
inline void Pose(CharacterDraw& a,const char* clip,float time,bool loop){
    if(!clip||!a.clips.contains(clip))clip=a.clips.contains("breathe")?"breathe":a.clips.contains("breath")?"breath":clip;
    if(clip)a.active_clip=clip;a.animation_time=time;a.animation_loop=loop;
}
inline bool SegmentBlocked(const std::vector<CollisionTriangle>& collision,const std::array<float,3>& from,const std::array<float,3>& to){
    const auto d=SubtractVector(to,from);const float len=std::sqrt(DotVector(d,d));
    return len>.0001F&&BasicRayDistance(collision,from,ScaleVector(d,1/len))<len;
}
}  // namespace fire2_detail

// Classes Fire2Runtime loads; quest_creatures_tests checks they
// are exactly the row-11 fire2 owners of creature_sys::CreatureOwnerOf.
inline bool IsFire2RuntimeClass(std::string_view cls){
    return cls=="hub2.spikybush"||cls=="hog2.doxie1"||cls=="hog2.firecrab"||cls=="harrypotter.rolllog";
}
bool LoadFire2Metadata(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::vector<CharacterDraw>& cast,const std::vector<CollisionTriangle>& collision,Fire2Runtime& output){
    if(census.status!=wand::Hp1ProfileStatus::ok)return false;
    Fire2Runtime result;
    std::map<std::string,const wand::Hp1ActorVisual*> names;
    for(const auto& a:census.actors)names.emplace(AsciiFold(a.object_name),&a);
    const auto floor_offset=[&](const std::array<float,3>& p,float* offset){
        float floor=0;if(!FindPropGroundBelow(collision,AddVector(p,{0,.5F,0}),&floor))return false;*offset=p[1]-floor;return true;};
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        // presentation-only NPCs (no gameplay owner): pigs and Hagrid's idle loop.
        if(cls=="harrypotter.pig"||cls=="hub2.h2hagrid"){
            const auto npc=std::ranges::find(cast,a.actor_reference,&CharacterDraw::actor_reference);
            if(npc==cast.end())continue;
            if(cls=="harrypotter.pig"){Fire2Pig pig;pig.actor=a.actor_reference;pig.seed=static_cast<std::uint32_t>(a.actor_reference)*2654435761U|1U;
                pig.lookup=fire2_detail::Clip(*npc,"lookup",.8F);pig.timer=2+Fire2PigRandom(pig)*3;result.pigs.push_back(pig);}
            else if(const auto idle=AsciiFold(SerializedName(a,"idleanimname"));!idle.empty()&&idle!="none"&&npc->clips.contains(idle))
                result.idles.emplace_back(a.actor_reference,idle);
            continue;
        }
        if(!IsFire2RuntimeClass(cls))continue;
        const auto actor=std::ranges::find(cast,a.actor_reference,&CharacterDraw::actor_reference);
        // Each rejection names the actor (cook verify and device logs).
        const auto reject=[&](const char* why){HPVR_LOGE("[hpvr.quest.fire2] status=REJECTED actor=%s reason=%s",a.object_name.c_str(),why);return false;};
        if(actor==cast.end())return reject("not in cast");
        if(cls=="hub2.spikybush"){
            Fire2Bush b;b.actor=a.actor_reference;b.state=spiky_bush::Make(static_cast<std::uint32_t>(a.actor_reference));
            b.draw_scale=a.draw_scale_serialized?a.draw_scale:spiky_bush::kDefaultDrawScale;
            b.radius=(a.collision_radius_serialized?a.collision_radius:48.F)*kMetersPerUnrealUnit;
            b.config={fire2_detail::Clip(*actor,"idle",1),fire2_detail::Clip(*actor,"wither",1)};
            // KillMaimDestroy spawns SpikyBushNoThorns; its 'wither' is the length of the wilt.
            if(const auto v=std::ranges::find(cast,bush_wither::VariantReference(b.actor),&CharacterDraw::actor_reference);v!=cast.end())
                b.config.wither_seconds=fire2_detail::Clip(*v,"wither",1);
            if(b.draw_scale<=0||b.draw_scale>10||b.radius<=0||b.radius>5)return reject("bush scale or radius");
            result.bushes.push_back(b);
        }else if(cls=="hog2.doxie1"){
            Fire2Doxie d;d.actor=a.actor_reference;d.tag=AsciiFold(a.tag);
            d.config.air_speed=SerializedFloat(a,"airspeed",0,200)*kMetersPerUnrealUnit;
            d.config.damage=static_cast<unsigned>(std::clamp(SerializedFloat(a,"ndoxiedamage",0,5),0.F,100.F));
            d.config.attack_delay=std::clamp(SerializedFloat(a,"nattackdelay",0,0),0.F,30.F);
            d.config.start_strength=std::clamp(SerializedFloat(a,"startstrength",0,1),.01F,100.F);
            d.config.hover_to_fly=fire2_detail::Clip(*actor,"hover_to_fly",.5F);
            d.config.hover_to_spin=fire2_detail::Clip(*actor,"hover_to_spin",.5F);
            if(!std::isfinite(d.config.air_speed)||d.config.air_speed<=0||d.config.air_speed>20)return reject("doxie AirSpeed");
            d.state=doxie::Make(fire2_detail::Position(*actor),d.config);
            result.doxies.push_back(std::move(d));
        }else if(cls=="hog2.firecrab"){
            Fire2Crab c;c.actor=a.actor_reference;
            c.config.time_on_back=std::clamp(SerializedFloat(a,"ftimespentonback",0,5),0.F,60.F);
            c.config.attack=fire2_detail::Clip(*actor,"attack",.5F);c.config.throw_object=fire2_detail::Clip(*actor,"throwobject2",.5F);
            c.config.flip_over=fire2_detail::Clip(*actor,"flipover",.5F);c.config.flip_back=fire2_detail::Clip(*actor,"flipback",.5F);
            c.state=fire_crab::Make(fire2_detail::Position(*actor),actor->base_yaw,c.config,static_cast<std::uint32_t>(a.actor_reference));
            result.crabs.push_back(c);
        }else{
            Fire2Log l;l.actor=a.actor_reference;l.state.position=fire2_detail::Position(*actor);l.state.yaw=actor->base_yaw;
            l.route.speed=SerializedFloat(a,"groundspeed",0,200)*kMetersPerUnrealUnit;
            const auto path=names.find(SerializedName(a,"firstpath"));
            const auto station=names.find(SerializedName(a,"stationdestination"));
            if(path==names.end()||station==names.end())return reject("rolllog path or station");
            // rolllog5 (the east log bridge, z~550) has no floor under it in the
            // cooked collision: it then rolls level at its authored height instead of rejecting the map.
            float lift=0;const bool grounded=floor_offset(l.state.position,&lift);
            if(!grounded)HPVR_LOGI("[hpvr.quest.fire2] status=AUTHORED_HEIGHT actor=%s",a.object_name.c_str());
            for(const auto* point:{path->second,station->second}){
                auto p=ActorLocalPosition(*point,start,yaw);float above=0;
                if(!grounded)p[1]=l.state.position[1];
                else if(!floor_offset(p,&above))return reject("rolllog route floor");
                else p[1]+=lift-above;
                l.route.points.push_back(p);
            }
            l.route.station_yaw=actor->base_yaw-float(station->second->rotation_units[1]-a.rotation_units[1])*kTau/65536.F;
            for(const auto& p:station->second->serialized_properties)
                if(AsciiFold(p.name)=="aidata"&&p.array_index<=0&&p.station_route)
                    l.route.behavior=static_cast<roll_log::StationBehavior>(std::min<std::uint8_t>(p.station_route->behavior,4));
            if(!std::isfinite(l.route.speed)||l.route.speed<=0||l.route.speed>20)return reject("rolllog GroundSpeed");
            result.logs.push_back(std::move(l));
        }
    }
    result.loaded=true;output=std::move(result);return true;
}

bool TriggerFire2(Fire2Runtime& s,std::int32_t reference){
    for(auto& d:s.doxies)if(d.actor==reference)return doxie::Trigger(d.state);
    return false;
}
// Any spell destroys a SpikyBush (retail TakeSpellEffect); the others only
// react to Flipendo. Returns true when the actor belongs to this runtime.
bool Fire2Spell(Fire2Runtime& s,std::int32_t reference,fire2::TargetSpell spell,const std::array<float,3>& caster){
    for(auto& b:s.bushes)if(b.actor==reference){if(spiky_bush::Destroy(b.state))b.pending_volley=true;return true;}
    const bool flip=spell==fire2::TargetSpell::flipendo;
    for(auto& d:s.doxies)if(d.actor==reference){if(flip)(void)doxie::Flipendo(d.state);return true;}
    for(auto& c:s.crabs)if(c.actor==reference){if(flip)(void)fire_crab::Flipendo(c.state,c.config,caster);return true;}
    for(auto& l:s.logs)if(l.actor==reference){if(flip)(void)roll_log::Flipendo(l.state,l.route);return true;}
    return false;
}
// Creatures react to the spell that was cast: Flipendo knocks doxies/crabs/logs, any spell kills
// a bush.
inline fire2::TargetSpell Fire2CastSpell(GestureSpell spell){
    return spell==GestureSpell::Flipendo?fire2::TargetSpell::flipendo:spell==GestureSpell::Incendio?fire2::TargetSpell::incendio:fire2::TargetSpell::none;
}
bool Fire2Targetable(const Fire2Runtime& s,std::int32_t reference){
    for(const auto& b:s.bushes)if(b.actor==reference)return spiky_bush::Alive(b.state);
    for(const auto& d:s.doxies)if(d.actor==reference)return doxie::Targetable(d.state);
    for(const auto& c:s.crabs)if(c.actor==reference)return fire_crab::Alive(c.state);
    for(const auto& l:s.logs)if(l.actor==reference)return l.state.phase==roll_log::Phase::waiting;
    return false;
}

Fire2Tick AdvanceFire2(Fire2Runtime& s,std::vector<CharacterDraw>& actors,const std::vector<CollisionTriangle>& collision,
    const std::array<float,3>& body,const std::array<float,3>& camera,float seconds,bool cutscene,const Fire2PainAt& pain_at){
    Fire2Tick tick;s.sounds.clear();s.sound_actors.clear();
    if(!s.loaded||!std::isfinite(seconds)||seconds<=0)return tick;
    const float dt=std::min(seconds,.05F);
    const auto actor_for=[&](std::int32_t ref)->CharacterDraw*{const auto a=std::ranges::find(actors,ref,&CharacterDraw::actor_reference);return a==actors.end()?nullptr:&*a;};
    const std::array<float,3> head=AddVector(body,{0,kPlayerCapsuleHalfHeightMeters*.5F,0});
    const creature_projectile::Capsule capsule{body,kPlayerCapsuleRadiusMeters,kPlayerCapsuleHalfHeightMeters};
    for(auto& b:s.bushes){
        auto* a=actor_for(b.actor);if(!a)continue;
        // The cooked SpikyBushNoThorns replaces a wilting bush: same placement, 'wither' once, no collision.
        auto* bare=actor_for(bush_wither::VariantReference(b.actor));
        const auto show_bare=[&]{
            bare->enabled=true;bare->collision_disabled=true;
            fire2_detail::Pose(*bare,"wither",b.state.phase==spiky_bush::Phase::withered?b.config.wither_seconds:b.state.elapsed,false);
        };
        // A new process restores the bank of a withered bush (its draw is saved disabled) without b.hidden.
        if(!b.hidden&&!a->enabled&&!spiky_bush::Alive(b.state)){
            b.hidden=true;
            if(bare){bare->cutscene_offset=a->cutscene_offset;bare->yaw=a->yaw;bare->desired_yaw=a->desired_yaw;}
        }
        if(b.hidden){
            if(!spiky_bush::Alive(b.state)){
                a->collision_disabled=true;
                if(bare){
                    if(spiky_bush::Advance(b.state,b.config,dt,1000,cutscene).wilt_sound){
                        s.sounds.emplace_back("spiky_bush_wilt",fire2_detail::Position(*a));s.sound_actors.push_back(b.actor);}
                    show_bare();
                }
                continue;
            }
            a->enabled=true;b.hidden=false;if(bare)bare->enabled=false;  // a restore revived it
        }
        if(!a->enabled)continue;
        const auto origin=fire2_detail::Position(*a);
        const auto d=SubtractVector(body,origin);const float distance=std::hypot(d[0],d[2]);
        if(!cutscene&&spiky_bush::Alive(b.state)&&distance<b.radius+kPlayerCapsuleRadiusMeters&&std::abs(d[1])<kPlayerCapsuleHalfHeightMeters+b.radius){
            (void)spiky_bush::Destroy(b.state);b.pending_volley=true;  // BaseHarry bump
        }
        const auto step=spiky_bush::Advance(b.state,b.config,dt,std::sqrt(DotVector(d,d)),cutscene);
        if((step.volley||b.pending_volley)&&s.shots.size()+spiky_bush::kSpikesPerVolley<=256){
            for(auto spike:spiky_bush::Volley(origin,b.draw_scale,head)){spike.visual_id=s.next_shot_id++;s.shots.push_back(spike);}  // id
            s.sounds.emplace_back("spiky_bush_shootlots"+std::to_string(1+(b.state.seed>>3)%4),origin);s.sound_actors.push_back(b.actor);
        }
        b.pending_volley=false;
        if(step.wilt_sound){s.sounds.emplace_back("spiky_bush_wilt",origin);s.sound_actors.push_back(b.actor);}
        fire2_detail::Pose(*a,step.clip,step.clip_time,step.loop);
        a->collision_disabled=!step.blocking;
        if(bare&&!spiky_bush::Alive(b.state)){
            bare->cutscene_offset=a->cutscene_offset;bare->yaw=a->yaw;bare->desired_yaw=a->desired_yaw;
            a->enabled=false;a->collision_disabled=true;b.hidden=true;show_bare();continue;
        }
        // Without the cooked SpikyBushNoThorns: like map 6's
        // PoseCreatures, the bush disappears once it has wilted instead of standing in its idle pose.
        if(b.state.phase==spiky_bush::Phase::withered&&!a->clips.contains("wither")){a->enabled=false;b.hidden=true;}
    }
    const doxie::Player player{body,camera,kPlayerCapsuleRadiusMeters,kPlayerCapsuleHalfHeightMeters};
    const doxie::Blocked wall=[&](const auto& from,const auto& to){return fire2_detail::SegmentBlocked(collision,from,to);};
    for(auto& x:s.doxies){
        auto* a=actor_for(x.actor);if(!a)continue;
        const auto step=doxie::Advance(x.state,x.config,dt,player,cutscene,wall);
        tick.damage+=step.damage;
        if(step.sound){s.sounds.emplace_back(step.sound,x.state.position);s.sound_actors.push_back(x.actor);}
        a->enabled=step.visible;a->collision_disabled=!step.targetable;
        a->cutscene_offset=SubtractVector(x.state.position,a->base_origin);
        const auto v=x.state.velocity;if(std::hypot(v[0],v[2])>.05F)a->yaw=a->desired_yaw=std::atan2(v[0],v[2]);
        fire2_detail::Pose(*a,step.clip,x.state.elapsed,step.loop);
    }
    for(auto& c:s.crabs){
        auto* a=actor_for(c.actor);if(!a)continue;
        if(pain_at&&fire_crab::Alive(c.state)&&pain_at(c.state.position).pain)fire_crab::ZonePain(c.state);
        const auto eye=AddVector(c.state.position,{0,.4F,0});
        const bool sees=!fire2_detail::SegmentBlocked(collision,eye,head)&&std::sqrt(DotVector(SubtractVector(head,eye),SubtractVector(head,eye)))<25;
        const auto walk=[&](const std::array<float,3>& from,const std::array<float,3>& to)->std::optional<std::array<float,3>>{
            if(fire2_detail::SegmentBlocked(collision,AddVector(from,{0,.2F,0}),AddVector(to,{0,.2F,0})))return std::nullopt;
            float floor=0;if(!FindPropGroundBelow(collision,AddVector(to,{0,.3F,0}),&floor)||std::abs(floor-from[1])>.35F)return std::nullopt;
            return std::array<float,3>{to[0],floor,to[2]};
        };
        const auto step=fire_crab::Advance(c.state,c.config,dt,body,sees,cutscene,walk);
        if(step.sound){s.sounds.emplace_back(step.sound,c.state.position);s.sound_actors.push_back(c.actor);}
        if(step.hit_sound){s.sounds.emplace_back(step.hit_sound,c.state.position);s.sound_actors.push_back(c.actor);}  // sound emitter
        if(step.blast&&s.shots.size()<256){
            creature_projectile::Projectile p;p.position=step.blast->position;p.velocity=step.blast->velocity;
            p.gravity=fire_crab::kBlastAcceleration;p.terminal_speed=fire_crab::kBlastTerminal;p.damage=fire_crab::kBlastDamage;p.radius=.1F;p.fire=true;
            p.visual_id=s.next_shot_id++;
            s.shots.push_back(p);
        }
        a->enabled=step.visible;
        a->cutscene_offset=SubtractVector(c.state.position,a->base_origin);
        a->yaw=a->desired_yaw=c.state.yaw;
        fire2_detail::Pose(*a,step.clip,step.clip_time,step.loop);
    }
    for(auto& l:s.logs){
        auto* a=actor_for(l.actor);if(!a)continue;
        const auto step=roll_log::Advance(l.state,l.route,dt);
        if(step.sound){s.sounds.emplace_back(step.sound,l.state.position);s.sound_actors.push_back(l.actor);}
        a->enabled=step.visible;
        a->cutscene_offset=SubtractVector(l.state.position,a->base_origin);
        a->yaw=a->desired_yaw=l.state.yaw;
        fire2_detail::Pose(*a,step.clip,l.state.elapsed,step.loop);
    }
    // Pigs and baseChar idle loops.
    for(auto& pig:s.pigs){
        auto* a=actor_for(pig.actor);if(!a)continue;
        if(!pig.looking){pig.timer-=dt;
            if(a->active_clip!="breath"&&a->clips.contains("breath")){a->active_clip="breath";a->animation_time=0;}a->animation_loop=true;
            if(pig.timer<=0){pig.looking=true;pig.elapsed=0;if(a->clips.contains("lookup")){a->active_clip="lookup";a->animation_time=0;a->animation_loop=false;}}}
        else if((pig.elapsed+=dt)>=pig.lookup){pig.looking=false;pig.timer=2+Fire2PigRandom(pig)*3;
            if(Fire2PigRandom(pig)>=.5F){s.sounds.emplace_back("pig_squeal1",fire2_detail::Position(*a));s.sound_actors.push_back(pig.actor);}}  // sound emitter
    }
    for(const auto& [ref,clip]:s.idles)if(auto* a=actor_for(ref);a&&a->enabled&&a->active_clip!=clip){a->active_clip=clip;a->animation_time=0;a->animation_loop=true;}
    const auto blocked=[&](const std::array<float,3>& from,const std::array<float,3>& to){return fire2_detail::SegmentBlocked(collision,from,to);};
    std::erase_if(s.shots,[&](auto& shot){
        const auto outcome=creature_projectile::Step(shot,dt,capsule,blocked,cutscene);
        if(outcome==creature_projectile::Outcome::hit_player)tick.damage+=shot.damage;
        if(outcome!=creature_projectile::Outcome::flying&&shot.visual_id&&s.shot_ends.size()<512)
            s.shot_ends.push_back({shot.visual_id,shot.position,shot.lift>0,outcome==creature_projectile::Outcome::hit_player});
        return outcome!=creature_projectile::Outcome::flying;
    });
    if(pain_at&&!cutscene){
        const pain_zone::Exposure exposure{pain_at(SubtractVector(body,{0,kPlayerCapsuleHalfHeightMeters*.9F,0})),pain_at(body),pain_at(head)};
        tick.zone_damage=pain_zone::Advance(s.pain,exposure,dt,true);
    }
    return tick;
}

// Checkpoint bank. Projectiles in flight are transient and not saved.
std::string SaveFire2(const Fire2Runtime& s){
    std::ostringstream out;out<<"FIRE2 1 "<<std::setprecision(9)<<s.bushes.size();
    for(const auto& b:s.bushes)out<<' '<<b.actor<<' '<<unsigned(b.state.phase)<<' '<<b.state.elapsed<<' '<<b.state.sleep<<' '<<b.state.seed<<' '<<b.state.wilt_sound_sent;
    out<<' '<<s.doxies.size();
    for(const auto& d:s.doxies){out<<' '<<d.actor<<' '<<unsigned(d.state.phase)<<' '<<d.state.strength<<' '<<d.state.elapsed;
        for(const auto* v:{&d.state.position,&d.state.home,&d.state.target,&d.state.velocity})for(float f:*v)out<<' '<<f;}
    out<<' '<<s.crabs.size();
    for(const auto& c:s.crabs){out<<' '<<c.actor<<' '<<unsigned(c.state.phase)<<' '<<c.state.yaw<<' '<<c.state.elapsed<<' '<<c.state.next_fire<<' '<<c.state.hits_left<<' '<<c.state.seed;
        for(float f:c.state.position)out<<' '<<f;}
    out<<' '<<s.logs.size();
    for(const auto& l:s.logs){out<<' '<<l.actor<<' '<<unsigned(l.state.phase)<<' '<<l.state.next<<' '<<l.state.yaw<<' '<<l.state.elapsed;for(float f:l.state.position)out<<' '<<f;}
    return out.str();
}
bool RestoreFire2(Fire2Runtime& s,const std::string& text){
    if(text.size()>32768)return false;
    auto next=s;std::istringstream in(text);std::string magic;unsigned version=0;std::size_t count=0;
    const auto finite=[](float v){return std::isfinite(v)&&std::abs(v)<5000;};
    const auto vec=[&](std::array<float,3>& v){for(auto& f:v)in>>f;return bool(in)&&std::ranges::all_of(v,finite);};
    if(!(in>>magic>>version>>count)||magic!="FIRE2"||version!=1||count!=next.bushes.size())return false;
    for(auto& b:next.bushes){std::int32_t ref=0;unsigned phase=0;
        if(!(in>>ref>>phase>>b.state.elapsed>>b.state.sleep>>b.state.seed>>b.state.wilt_sound_sent)||ref!=b.actor||phase>3||
            !finite(b.state.elapsed)||b.state.elapsed<0||!finite(b.state.sleep))return false;
        b.state.phase=static_cast<spiky_bush::Phase>(phase);b.pending_volley=false;}
    if(!(in>>count)||count!=next.doxies.size())return false;
    for(auto& d:next.doxies){std::int32_t ref=0;unsigned phase=0;
        if(!(in>>ref>>phase>>d.state.strength>>d.state.elapsed)||ref!=d.actor||phase>8||!finite(d.state.strength)||!finite(d.state.elapsed)||d.state.elapsed<0)return false;
        d.state.phase=static_cast<doxie::Phase>(phase);
        if(!vec(d.state.position)||!vec(d.state.home)||!vec(d.state.target)||!vec(d.state.velocity))return false;}
    if(!(in>>count)||count!=next.crabs.size())return false;
    for(auto& c:next.crabs){std::int32_t ref=0;unsigned phase=0;
        if(!(in>>ref>>phase>>c.state.yaw>>c.state.elapsed>>c.state.next_fire>>c.state.hits_left>>c.state.seed)||ref!=c.actor||phase>7||
            !finite(c.state.yaw)||!finite(c.state.elapsed)||c.state.elapsed<0||!finite(c.state.next_fire)||c.state.hits_left>8||!vec(c.state.position))return false;
        c.state.phase=static_cast<fire_crab::Phase>(phase);c.state.shot_fired=false;
        // A save taken mid-volley resumes wandering rather than replaying shots.
        if(c.state.phase==fire_crab::Phase::attack||c.state.phase==fire_crab::Phase::throwing){c.state.phase=fire_crab::Phase::wander;c.state.elapsed=0;}}
    if(!(in>>count)||count!=next.logs.size())return false;
    for(auto& l:next.logs){std::int32_t ref=0;unsigned phase=0;
        if(!(in>>ref>>phase>>l.state.next>>l.state.yaw>>l.state.elapsed)||ref!=l.actor||phase>4||l.state.next>l.route.points.size()||
            !finite(l.state.yaw)||!finite(l.state.elapsed)||l.state.elapsed<0||!vec(l.state.position))return false;
        l.state.phase=static_cast<roll_log::Phase>(phase);}
    in>>std::ws;if(!in.eof())return false;
    next.shots.clear();next.shot_ends.clear();next.pain={};s=std::move(next);return true;  // shot_ends
}

// Scene-space pain lookup over the challenge's BSP zone query.
Fire2PainAt Fire2ZonePain(const ChallengeRuntime& c){
    return [&c](const std::array<float,3>& scene){
        const auto world=AddVector(RotateYaw(scene,-c.source_yaw),c.source_origin);
        return c.zones.PainAt({-world[2]/kMetersPerUnrealUnit,world[0]/kMetersPerUnrealUnit,world[1]/kMetersPerUnrealUnit});
    };
}
// One challenge tick for map 11: grounds snails/tentacula plus Fire2Runtime.
// Sounds are left in grounds.sounds and fire2.sounds for the caller to play.
Fire2Tick AdvanceFire2Challenge(Fire2Runtime& fire2,GroundsRuntime& grounds,std::vector<CharacterDraw>& actors,ChallengeRuntime& c,
    const std::vector<CollisionTriangle>& collision,const std::array<float,3>& body,const std::array<float,3>& camera,
    float step,bool cutscene,std::int32_t speaker){
    const unsigned walkers=AdvanceGrounds(grounds,actors,c.graph,collision,body,step,cutscene,speaker);
    auto tick=AdvanceFire2(fire2,actors,collision,body,camera,step,cutscene,Fire2ZonePain(c));
    tick.damage+=walkers;
    return tick;
}

// Maps whose snail slime is drawn: the grounds rows and any row whose census
// counts carry snails (Lev2_Fire2: they run in s.grounds but the row is not kMapGrounds).
constexpr bool DrawsSnailTrails(unsigned map_id){return HasGroundsRuntime(map_id)||HasGroundsSnails(map_id)||QuestMapCounts(map_id).grounds_snails>0;}
