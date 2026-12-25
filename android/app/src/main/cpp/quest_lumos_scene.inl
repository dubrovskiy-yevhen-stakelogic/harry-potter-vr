// Lumos reveal runtime for Lev3_Lumos, Lev3_DungeonB and Lev4_Sneak. Each Lumos spellTrigger
// fires one Event whose receivers are a gargoyle, a TriggerLight, a TriggeredViewFlash, platform
// movers (DelayTime) and sometimes a ParticleTrigger that switches on a LumosPlatform shimmer.
// The map event graph already routes the Event; this file gives those receivers behaviour.
// Portable logic lives in hpvr/quest_lumos*.h and hpvr/quest_gargoyle.h, included at the top of
// quest_scene.cpp (this file is inside its namespace).

struct LumosGargoyle {
    std::int32_t actor_reference=0;
    std::string tag;
    std::array<float,3> position{};
    gargoyle::State state;
};
struct LumosScene {
    bool active=false;
    std::vector<LumosGargoyle> gargoyles;
    std::vector<std::pair<std::string,lumos::TriggerLight>> lights; // tag, light
    std::vector<std::int32_t> flashes;
    std::vector<std::pair<std::string,lumos::ParticleSequence>> sequences; // tag, sequence
    std::vector<lumos::PlatformParticles> platforms;
    std::map<std::string,std::int32_t> platform_movers; // particle tag -> AttachTag mover
    // world_fx owns the LumosPlatform emitters, the
    // TriggerLight glows and the view flash; these are its emitters' load positions.
    std::map<std::int32_t,std::array<float,3>> platform_base; // platform actor -> world_fx position
    std::vector<lumos::MoverDelay> delays;
    lumos::ViewFlash flash;
    // The Lumos projectile reuses SpellProjectile; only its flight differs.
    bool projectile=false,projectile_locked=false;
    lumos::FlightState flight;
    float arrival_seconds=0;
    // PEEVES_STUB, for cooks without the Peeves fight: the Event Peevesdies of tut3Peeves
    // (waitforTriggerLumos) is the only thing that reopens the arena.
    std::int32_t peeves_stub_actor=0;
    float peeves_stub_remaining=-1;
};
struct LumosStep {
    std::vector<std::int32_t> start_movers;
    std::vector<std::array<float,3>> growls;
};

namespace lumos_scene {
inline const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& a,std::string_view name,std::int64_t index=0){
    for(const auto& p:a.serialized_properties)
        if(AsciiFold(p.name)==name&&std::max<std::int64_t>(0,p.array_index)==index)return &p;
    return nullptr;
}
inline unsigned Byte(const wand::Hp1ActorVisual& a,std::string_view name,unsigned fallback){
    const auto* p=Property(a,name);return p&&p->value.size()==1?p->value[0]:fallback;
}
inline bool Boolean(const wand::Hp1ActorVisual& a,std::string_view name,bool fallback){
    const auto* p=Property(a,name);return p&&p->boolean_value_serialized?p->boolean_value:fallback;
}
inline float FloatParam(const wand::Hp1ActorVisual& a,std::string_view name,float fallback){
    const auto* p=Property(a,name);
    if(!p)return fallback;
    float value=fallback;
    if(p->value.size()==8||p->value.size()==4)std::memcpy(&value,p->value.data(),4);
    return std::isfinite(value)&&value>=0&&value<10000?value:fallback;
}
inline std::array<float,3> Color(const wand::Hp1ActorVisual& a,std::string_view name,std::array<float,3> fallback){
    const auto* p=Property(a,name);
    if(p&&p->value.size()>=3)return {p->value[0]/255.0F,p->value[1]/255.0F,p->value[2]/255.0F};
    return fallback;
}
}  // namespace lumos_scene

// Loads nothing (and succeeds) on maps without Lumos reveals, so shipped maps
// are unaffected. Platform movers are forced PF_Invisible in vertices.
bool LoadLumosScene(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::vector<DoorDraw>& doors,std::vector<GpuVertex>& vertices,LumosScene& output){
    using namespace lumos_scene;
    LumosScene scene;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(cls==gargoyle::kClass)scene.active=true;
        if(cls=="hpbase.spelltrigger"&&lumos::IsLumosVulnerability(Byte(a,"evulnerabletospell",0)))scene.active=true;
    }
    if(!scene.active){output=std::move(scene);return true;}
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        const auto tag=AsciiFold(a.tag);
        if(cls==gargoyle::kClass){
            scene.gargoyles.push_back({a.actor_reference,tag,ActorLocalPosition(a,start,yaw),{}});
        }else if(cls=="engine.triggerlight"){
            lumos::TriggerLight light;
            light.actor_reference=a.actor_reference;light.mode=lumos::ParseLightMode(AsciiFold(a.initial_state));
            light.change_time=std::clamp(SerializedFloat(a,"changetime",0,2),0.0F,60.0F);
            // The census decodes Actor light bytes into fields; fall back to raw properties.
            light.brightness=(a.light_brightness_serialized?a.light_brightness:Byte(a,"lightbrightness",64))/255.0F;
            light.hue=static_cast<std::uint8_t>(a.light_hue_serialized?a.light_hue:Byte(a,"lighthue",0));
            light.saturation=static_cast<std::uint8_t>(a.light_saturation_serialized?a.light_saturation:Byte(a,"lightsaturation",255));
            light.radius_uu=static_cast<float>(a.light_radius_serialized?a.light_radius:Byte(a,"lightradius",64));
            light.initially_on=Boolean(a,"binitiallyon",false);light.position=ActorLocalPosition(a,start,yaw);
            lumos::BeginLight(light);scene.lights.emplace_back(tag,light);
        }else if(cls=="hpbase.triggeredviewflash"){
            scene.flashes.push_back(a.actor_reference);
        }else if(cls=="engine.particletrigger"){
            lumos::ParticleSequence sequence;sequence.actor_reference=a.actor_reference;
            sequence.instant=Boolean(a,"bparticleinstant",false);
            for(std::int64_t i=0;i<16;++i){
                const auto* event=Property(a,"outevents",i);
                const float delay=std::clamp(SerializedFloat(a,"outdelays",i,0),0.0F,3600.0F);
                if(event&&event->text_value_serialized&&!event->text_value.empty()&&AsciiFold(event->text_value)!="none")
                    sequence.outputs.emplace_back(AsciiFold(event->text_value),delay);
            }
            scene.sequences.emplace_back(tag,std::move(sequence));
        }else if(cls=="hpparticle.lumosplatform"){
            lumos::PlatformParticles p;p.actor_reference=a.actor_reference;p.tag=tag;
            p.origin=ActorLocalPosition(a,start,yaw);
            p.source_uu={FloatParam(a,"sourcewidth",p.source_uu[0]),FloatParam(a,"sourceheight",p.source_uu[1]),
                FloatParam(a,"sourcedepth",p.source_uu[2])};
            p.color_start=Color(a,"colorstart",p.color_start);p.color_end=Color(a,"colorend",p.color_end);
            p.emitting=Boolean(a,"bemit",true);p.hidden=a.hidden;
            if(scene.platforms.size()<ambient::kMaximumAmbientEmitters)scene.platforms.push_back(std::move(p));
        }
    }
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(!cls.starts_with("engine.")||!cls.ends_with("mover"))continue;
        const float delay=SerializedFloat(a,"delaytime",0,0);
        if(std::isfinite(delay)&&delay>0)scene.delays.push_back({a.actor_reference,std::min(delay,3600.0F)});
        const auto attach=SerializedName(a,"attachtag");
        if(attach.empty()||std::ranges::none_of(scene.platforms,[&](const auto& p){return p.tag==attach;}))continue;
        scene.platform_movers[attach]=a.actor_reference;
        for(const auto& d:doors)if(d.actor_reference==a.actor_reference)
            for(std::uint32_t i=d.first_vertex;i<d.first_vertex+d.vertex_count&&i<vertices.size();++i)
                vertices[i].polygon_flags=lumos::PlatformPolygonFlags(vertices[i].polygon_flags);
    }
    HPVR_LOGI("[hpvr.quest.lumos] gargoyles=%zu lights=%zu flashes=%zu particle_triggers=%zu platforms=%zu delayed_movers=%zu",
        scene.gargoyles.size(),scene.lights.size(),scene.flashes.size(),scene.sequences.size(),scene.platforms.size(),scene.delays.size());
    output=std::move(scene);
    return true;
}

inline void PoseLumosGargoyle(CharacterDraw& draw,const gargoyle::Pose& pose){
    const std::string clip(pose.clip);
    if(!draw.clips.contains(clip))return;
    if(draw.active_clip!=clip||pose.restarted)draw.animation_time=0;
    draw.active_clip=clip;draw.animation_loop=pose.loop;
}

// True when ref is a Lumos receiver (the caller then skips its generic
// actor_trigger handling). The gargoyle's own Event is fired through Signal.
bool HandleLumosTrigger(LumosScene& scene,std::int32_t ref,std::vector<CharacterDraw>& draws,MapEventGraph& graph){
    if(!scene.active)return false;
    bool handled=false;
    for(auto& g:scene.gargoyles)if(g.actor_reference==ref){
        handled=true;
        if(!gargoyle::Trigger(g.state))continue;
        for(auto& d:draws)if(d.actor_reference==ref)PoseLumosGargoyle(d,gargoyle::Advance(g.state,0,0));
        (void)graph.Signal(ref);
        HPVR_LOGI("[hpvr.quest.lumos] gargoyle=%d status=CHANGE2GREEN",ref);
    }
    for(auto& [tag,light]:scene.lights)if(light.actor_reference==ref){lumos::TriggerLightOn(light);handled=true;}
    if(std::ranges::find(scene.flashes,ref)!=scene.flashes.end()){lumos::TriggerFlash(scene.flash);handled=true;}
    for(auto& [tag,sequence]:scene.sequences)if(sequence.actor_reference==ref){(void)lumos::TriggerSequence(sequence);handled=true;}
    return handled;
}

// Mover DelayTime: true when this opening must wait (AdvanceLumosScene later
// returns the mover in start_movers).
[[maybe_unused]] bool DeferLumosMover(LumosScene& scene,std::int32_t ref,bool opening){
    for(auto& d:scene.delays)if(d.actor_reference==ref)return lumos::DeferOpen(d,opening);
    return false;
}
[[maybe_unused]] bool LumosMoverWaiting(const LumosScene& scene,std::int32_t ref){
    return std::ranges::any_of(scene.delays,[&](const auto& d){return d.actor_reference==ref&&d.remaining>=0;});
}

// Engine.ParticleTrigger is its own graph node kind; each toggled ParticleFX emits
// actor_trigger(enabled = emitting && shown), which keeps the LumosPlatform shimmer state in
// step. Never consumes the effect.
void SyncLumosPlatform(LumosScene& scene,std::int32_t ref,bool emitting){
    if(!scene.active)return;
    for(auto& p:scene.platforms)if(p.actor_reference==ref)p.emitting=emitting;
}
void ToggleLumosParticles(LumosScene& scene,const std::string& tag,bool instant){
    for(auto& p:scene.platforms)if(p.tag==tag)lumos::ToggleParticles(p,instant);
}

LumosStep AdvanceLumosScene(LumosScene& scene,float step,std::vector<CharacterDraw>& draws){
    LumosStep result;
    if(!scene.active)return result;
    for(auto& g:scene.gargoyles){
        if(g.state.phase!=gargoyle::Phase::changing)continue;
        for(auto& d:draws)if(d.actor_reference==g.actor_reference){
            const auto clip=d.clips.find(std::string(gargoyle::kChangeClip));
            const auto pose=gargoyle::Advance(g.state,step,clip==d.clips.end()?0.0F:clip->second.duration);
            PoseLumosGargoyle(d,pose);
            if(pose.growl)result.growls.push_back(AddVector(d.base_origin,d.cutscene_offset));
        }
    }
    for(auto& [tag,light]:scene.lights)lumos::AdvanceLight(light,step);
    lumos::AdvanceFlash(scene.flash,step);
    std::vector<std::string> due;
    for(auto& [tag,sequence]:scene.sequences){
        due.clear();lumos::AdvanceSequence(sequence,step,&due);
        for(const auto& name:due)ToggleLumosParticles(scene,name,sequence.instant);
    }
    for(auto& d:scene.delays)if(lumos::ElapseDelay(d,step))result.start_movers.push_back(d.actor_reference);
    return result;
}

void RestorePeevesStub(LumosScene& scene,const MapEventGraph& graph);  // below

// A save never records transient reveal state. Rebuild it from the graph: a
// consumed Lumos spellTrigger means its whole fan-out (through Dispatchers)
// already happened. Deferred openings that a save caught mid-delay restart.
void RestoreLumosScene(LumosScene& scene,const LumosScene& initial,const MapEventGraph& graph,
    const std::vector<ChallengeSpatial>& spatial,std::vector<CharacterDraw>& draws,std::vector<DoorDraw>& doors){
    if(!initial.active)return;
    scene=initial;
    std::set<std::string> tags;std::vector<std::string> work;
    for(const auto& zone:spatial)if(zone.spell&&lumos::IsLumosSpellName(zone.spell_name)){
        const auto* node=graph.Find(zone.reference);
        if(node&&node->consumed&&!node->event.empty())work.push_back(node->event);
    }
    while(!work.empty()&&tags.size()<256){
        const auto tag=work.back();work.pop_back();
        if(!tags.insert(tag).second)continue;
        for(const auto& node:graph.nodes())if(node.tag==tag&&node.kind==MapEventNodeKind::dispatcher)
            for(const auto& [next,delay]:node.outputs){(void)delay;work.push_back(next);}
    }
    for(auto& g:scene.gargoyles)if(tags.contains(g.tag)){
        gargoyle::Settle(g.state);
        for(auto& d:draws)if(d.actor_reference==g.actor_reference)PoseLumosGargoyle(d,gargoyle::Current(g.state));
    }
    for(auto& [tag,light]:scene.lights)if(tags.contains(tag)){lumos::TriggerLightOn(light);light.alpha=light.direction>0?1.0F:0.0F;}
    for(auto& [tag,sequence]:scene.sequences)if(tags.contains(tag))
        for(const auto& [name,delay]:sequence.outputs){(void)delay;ToggleLumosParticles(scene,name,sequence.instant);}
    for(auto& d:doors){
        const auto delay=std::ranges::find_if(scene.delays,[&](const auto& m){return m.actor_reference==d.actor_reference;});
        if(delay==scene.delays.end()||!d.opening||d.motion.moving||d.motion.current!=0||d.completion_sent)continue;
        d.motion.seconds=d.open_seconds;
        if(movers::Start(d.motion,true,d.looping&&d.loop_started))d.hold=0;
    }
    RestorePeevesStub(scene,graph);
}

// PEEVES_STUB. Lev3_Lumos Trigger2 -> PeevesDispatcher ->
// Dispatcher4 fires PeevesEncounter (tut3peeves2) and, at a cumulative 2.0 s, Pdoor1,
// which lowers the four arena doors (Mover41/42/43/48, MoveTime up to 2 s). Only
// tut3peeves2's Event Peevesdies (fired from its dieing state) reopens them through
// Dispatcher5. Without the tut3Peeves fight (an older cook) a non-return map signals Peevesdies 4
// s after the encounter, as on a retail Peeves defeat.
inline constexpr float kPeevesStubSeconds=4.0F;
inline bool IsPeevesStubNode(const MapEventNode* node){
    return node&&node->kind==MapEventNodeKind::actor&&node->class_name=="tut3.tut3peeves"&&!node->event.empty();
}
bool ArmPeevesStub(LumosScene& scene,const MapEventGraph& graph,std::int32_t ref){
    const auto* node=graph.Find(ref);
    if(!scene.active||!IsPeevesStubNode(node))return false;
    if(!node->signaled&&scene.peeves_stub_remaining<0){
        scene.peeves_stub_actor=ref;scene.peeves_stub_remaining=kPeevesStubSeconds;
        HPVR_LOGI("[hpvr.quest.lumos] peeves=%d status=PEEVES_STUB event=%s after=%.1fs",ref,node->event.c_str(),kPeevesStubSeconds);
    }
    return true;
}
bool AdvancePeevesStub(LumosScene& scene,float step,MapEventGraph& graph){
    if(scene.peeves_stub_remaining<0)return false;
    scene.peeves_stub_remaining-=step;
    if(scene.peeves_stub_remaining>0)return false;
    scene.peeves_stub_remaining=-1;
    const bool fired=graph.Signal(scene.peeves_stub_actor);
    HPVR_LOGI("[hpvr.quest.lumos] peeves=%d status=PEEVES_STUB_DEFEATED signal=%d",scene.peeves_stub_actor,fired?1:0);
    return fired;
}
// A save keeps only graph state: a consumed Trigger whose Event chain (through
// Dispatchers) reaches an unsignaled tut3Peeves means the encounter began; re-arm.
void RestorePeevesStub(LumosScene& scene,const MapEventGraph& graph){
    scene.peeves_stub_actor=0;scene.peeves_stub_remaining=-1;
    for(const auto& peeves:graph.nodes()){
        if(!IsPeevesStubNode(&peeves)||peeves.signaled||peeves.tag.empty())continue;
        std::set<std::string> tags;std::vector<std::string> work;
        for(const auto& t:graph.nodes())if(t.kind==MapEventNodeKind::trigger&&t.consumed&&!t.event.empty())work.push_back(t.event);
        while(!work.empty()&&tags.size()<256){
            const auto tag=work.back();work.pop_back();
            if(!tags.insert(tag).second)continue;
            for(const auto& n:graph.nodes())if(n.tag==tag&&n.kind==MapEventNodeKind::dispatcher)
                for(const auto& [next,delay]:n.outputs){(void)delay;work.push_back(next);}
        }
        if(tags.contains(peeves.tag))(void)ArmPeevesStub(scene,graph,peeves.actor_reference);
    }
}

// UE1 PF_FlatShaded (0x40000000) is an editor-only Polys flag that the Lev3_Lumos
// Bridges decks Mover10/11/13 carry in their brush Polys. The shader reads the same bit as its UI
// flag (clamped UVs, no exposure), so the cook verify counts it on the cooked mover vertices and
// requires none.
[[maybe_unused]] std::size_t CountMoverEditorPolyFlags(const std::vector<DoorDraw>& doors,const std::vector<GpuVertex>& vertices){
    std::size_t count=0;
    for(const auto& d:doors)for(std::uint32_t i=d.first_vertex;i<d.first_vertex+d.vertex_count&&i<vertices.size();++i)
        count+=(vertices[i].polygon_flags&0x40000000U)!=0;
    return count;
}
// The Lev3_Lumos arena fight on the map-4 peeves::Battle. tut3peeves2
// (Tag PeevesEncounter, InitialState waitforTriggerLumos) loops sleep(2.4) +
// turntoward(playerHarry) until Dispatcher4 triggers it; Trigger goes straight to
// 'patrol' (HPath_A0 -> basestation0, AIdata legs), Flipendo hits lower hitCount,
// and 'dieing' fires Event Peevesdies (Dispatcher5 reopens Pdoor1, Dispatcher8
// retriggers MusicFifteen, CutScene4) before he leaves along HPath_F1.
bool TriggerLumosArenaPeeves(ReturnRuntime& state,std::vector<CharacterDraw>& actors){
    const auto actor=std::ranges::find_if(actors,[&](const auto& a){return a.actor_reference==state.metadata.peeves_actor;});
    if(actor==actors.end()||!peeves::ActivatePatrol(state.battle,AddVector(actor->base_origin,actor->cutscene_offset),state.route))return false;
    actor->enabled=true;
    HPVR_LOGI("[hpvr.quest.lumos.peeves] actor=%d status=PATROL hits=%u",state.metadata.peeves_actor,state.battle.motion.hits_left);
    return true;
}
peeves::BattleStep AdvanceLumosArenaPeeves(ReturnRuntime& state,std::vector<CharacterDraw>& actors,
    MapEventGraph& graph,float seconds,const std::array<float,3>& player){
    if(state.battle.motion.phase==peeves::Phase::Dormant){
        state.voice.clear();
        for(auto& a:actors)if(a.actor_reference==state.metadata.peeves_actor){
            const auto d=SubtractVector(player,AddVector(a.base_origin,a.cutscene_offset));
            if(std::hypot(d[0],d[2])>.001F)a.desired_yaw=std::atan2(d[0],d[2]);
        }
        return {};
    }
    const bool was_sent=state.battle.motion.completion_sent;
    auto out=AdvanceReturnPeeves(state,actors,graph,seconds,player);
    if(!was_sent&&state.battle.motion.completion_sent)
        HPVR_LOGI("[hpvr.quest.lumos.peeves] actor=%d status=DEFEATED event=%s",state.metadata.peeves_actor,state.metadata.peeves_defeated.c_str());
    return out;
}
// tut3Peeves.TakeSpellEffect: only spellflip lowers hitCount; any other spell
// (Lumos, Wingardium, ...) is swallowed. peeves::Hit refuses outside Vulnerable.
bool LumosArenaPeevesSpell(ReturnRuntime& state,GestureSpell spell){
    return spell==GestureSpell::Flipendo&&peeves::Hit(state.battle);
}
// After a restore: the graph decides. A signaled Peevesdies means he already left;
// a PEEVES_STUB save caught mid-encounter (stub re-armed by RestoreLumosScene)
// resumes the real fight. The stub never runs while the battle is loaded.
void ReconcileLumosArenaPeeves(ReturnRuntime& state,LumosScene& scene,const MapEventGraph& graph,std::vector<CharacterDraw>& actors){
    const auto* node=graph.Find(state.metadata.peeves_actor);
    auto& m=state.battle.motion;
    const bool stub_encounter=scene.peeves_stub_remaining>=0&&scene.peeves_stub_actor==state.metadata.peeves_actor;
    scene.peeves_stub_remaining=-1;scene.peeves_stub_actor=0;
    if(node&&node->signaled&&m.phase!=peeves::Phase::Complete){
        state.battle={};state.apples={};m.phase=peeves::Phase::Complete;m.hits_left=0;m.completion_sent=true;
        for(auto& a:actors)if(a.actor_reference==state.metadata.peeves_actor)a.enabled=false;
    }else if(stub_encounter&&m.phase==peeves::Phase::Dormant)(void)TriggerLumosArenaPeeves(state,actors);
}

// Retail flight: 170 uu/s, LifeSpan 3.3 s, homing when locked. A Lumos that
// expires before its target fizzles there (no Spell event).
void BeginLumosProjectile(LumosScene& scene,bool lumos_spell,bool locked){
    scene.projectile=lumos_spell;scene.projectile_locked=locked;
    scene.flight=lumos::BeginFlight();scene.arrival_seconds=0;
}
float AdvanceLumosProjectile(LumosScene& scene,SpellProjectile& projectile,float step,std::int32_t* impact_actor){
    if(!scene.projectile)return std::min(projectile.terminal_distance_m,projectile.distance_m+step*SpellSpeedMetersPerSecond(projectile.spell));
    lumos::AdvanceFlight(scene.flight,step,scene.projectile_locked);
    const float distance=scene.flight.distance_uu*kMetersPerUnrealUnit;
    if(scene.flight.expired&&distance<projectile.terminal_distance_m){
        projectile.terminal_distance_m=distance;
        if(impact_actor)*impact_actor=0;
    }
    if(distance>=projectile.terminal_distance_m)scene.arrival_seconds=scene.flight.age_s;
    return std::min(projectile.terminal_distance_m,distance);
}
std::vector<OriginalSpellParticle> LumosProjectileParticles(const LumosScene& scene,const SpellProjectile& projectile){
    const float flight=projectile.flying?scene.flight.age_s:scene.arrival_seconds;
    const float elapsed=projectile.flying?flight:flight+projectile.impact_seconds;
    return lumos::BuildLumosSpellParticles(projectile.origin,projectile.direction,elapsed,flight,
        projectile.flying?projectile.distance_m:projectile.terminal_distance_m,projectile.impacting,projectile.target.serial);
}

[[maybe_unused]] void AppendLumosEmitters(const LumosScene& scene,const std::vector<DoorDraw>& doors,std::vector<ambient::Emitter>& output){
    if(!scene.active)return;
    for(const auto& p:scene.platforms){
        std::array<float,3> offset{};
        if(const auto mover=scene.platform_movers.find(p.tag);mover!=scene.platform_movers.end())
            for(const auto& d:doors)if(d.actor_reference==mover->second){offset=SubtractVector(MoverPoint(d,d.pivot),d.pivot);break;}
        if(output.size()<ambient::kMaximumAmbientEmitters)output.push_back(lumos::PlatformEmitter(p,offset));
    }
}
// world_fx draws every ParticleFX, including the LumosPlatform shimmer, TriggerLight glows and
// TriggeredViewFlash; its graph ParticleTrigger node toggles the platforms. Lumos only moves
// those emitters with their AttachTag movers (world_fx's AttachTag-rider hook).
[[maybe_unused]] void BindLumosPlatformsToWorldFx(LumosScene& scene,const world_fx::World& world){
    scene.platform_base.clear();
    for(const auto& p:scene.platforms)
        if(const auto found=world.emitter_by_reference.find(p.actor_reference);found!=world.emitter_by_reference.end())
            scene.platform_base[p.actor_reference]=world.emitters[found->second].position;
}
[[maybe_unused]] void FollowLumosPlatformMovers(const LumosScene& scene,const std::vector<DoorDraw>& doors,world_fx::World& world){
    if(!scene.active)return;
    for(const auto& p:scene.platforms){
        const auto base=scene.platform_base.find(p.actor_reference);
        const auto mover=scene.platform_movers.find(p.tag);
        if(base==scene.platform_base.end()||mover==scene.platform_movers.end())continue;
        for(const auto& d:doors)if(d.actor_reference==mover->second){
            world_fx::SetEmitterPosition(world,p.actor_reference,AddVector(base->second,SubtractVector(MoverPoint(d,d.pivot),d.pivot)));
            break;
        }
    }
}

// world_fx draws the LumosPlatform shimmers; keep each one
// on its AttachTag mover (the platform mesh itself is PF_Invisible on Lev3_Lumos).
// Both p.origin and the world_fx emitter are player-start local scene metres.
void SyncLumosPlatformEmitters(world_fx::World& world,const LumosScene& scene,const std::vector<DoorDraw>& doors){
    if(!scene.active)return;
    for(const auto& [tag,mover]:scene.platform_movers){
        const auto d=std::ranges::find_if(doors,[&](const DoorDraw& door){return door.actor_reference==mover;});
        if(d==doors.end())continue;
        const auto offset=SubtractVector(MoverPoint(*d,d->pivot),d->pivot);
        for(const auto& p:scene.platforms)
            if(p.tag==tag)world_fx::SetEmitterPosition(world,p.actor_reference,AddVector(p.origin,offset));
    }
}
[[maybe_unused]] void AppendLumosGlows(const LumosScene& scene,std::vector<GlowEmitter>& output){
    if(!scene.active)return;
    for(const auto& [tag,light]:scene.lights){
        (void)tag;const float intensity=lumos::LightIntensity(light);
        if(intensity>.01F)output.push_back({light.position,lumos::GlowRadiusMeters(light),2.5F*intensity,0});
    }
}
