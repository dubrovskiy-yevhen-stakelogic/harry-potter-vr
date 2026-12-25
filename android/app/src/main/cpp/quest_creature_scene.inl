// Creature maps on the CreatureDirector. Everything the controllers need is read by
// creature_sys::LoadCreatureCensus from the owned level: Devil's Snare and its encounter relay,
// spiky bushes, doxies with their patrol triggers and reroutes, venomous tentacula, SpecialEvent
// damage, pain zones and BlockPlayer/BlockAll volumes. This file adds the scene side that the
// director leaves to its host: the Unreal frame, owned clip tables, Trigger RepeatTriggerTime,
// AttachTag movers that carry blockers, checkpoint bookkeeping and the spike sprites. CPU-shared
// (prepare tool, host tests).
#include "quest_creatures_runtime.inl"
// hpvr/quest_creature_owners.h is included at file scope by quest_scene.cpp.

struct CreatureRuntime {
    creature_sys::CreatureCensus census;          // as loaded; reused for restores
    creature_sys::CreatureDirector director;
    CreatureFrame frame;
    std::uint32_t seed=1;
    std::map<std::string,creature_sys::ClipTable,std::less<>> clips; // folded class -> owned clip seconds
    std::map<std::int32_t,std::int32_t> blocker_movers;   // blocker -> AttachTag mover (TreeBlocker rides Mover51)
    std::map<std::int32_t,float> repeat_triggers;         // Trigger RepeatTriggerTime (seconds)
    // Trigger.Touch arms SetTimer(RepeatTriggerTime) on an accepted touch;
    // Trigger.Timer re-Touches while Harry stays inside, else stops timing.
    struct RepeatTimer{double since=0,seen_ready=0;bool armed=false;};   // seen_ready 0 = a fresh graph node
    std::map<std::int32_t,RepeatTimer> repeat_timers;
    bool pending_pit_death=false,pending_kill=false;   // deaths that fired during a cutscene
    std::set<std::int32_t> targetable;                   // actors whose last pose accepts spells
    std::string saved;                                    // last director.Serialize()
    std::vector<std::pair<std::string,std::array<float,3>>> sounds;
    // SpikyBushNoThorns draws already shown (quest_bush_wither.h); a restore
    // shows the next ones at the end of 'wither'.
    std::set<std::int32_t> withers_shown;bool withers_restored=false;
    [[nodiscard]] std::size_t tentacula()const{return census.heads.size()+census.roots.size();}
};

// Creature classes (drawn actors) the director implements; gnomes keep the
// castle gnome AI and ZoneInfo pain zones are not drawn. The
// class list is creature_sys::IsDirectorClass (quest_creature_owners.h); on a
// given row CreatureOwnerOf decides whether the director or a map controller
// runs it.
inline bool IsCreatureDirectorClass(std::string_view cls){
    return creature_sys::IsDirectorClass(cls)&&creature_sys::CreatureOwnerClass(cls)!=creature_sys::kPainZoneClass;
}

bool LoadCreatureMetadata(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
    const std::vector<CharacterDraw>& cast,const std::map<std::int32_t,std::int32_t>& attachments,CreatureRuntime& output,
    const wand::Hp1BspTopology* topology=nullptr,std::optional<creature_sys::CreatureOwnerRow> owner_row=std::nullopt){
    if(census.status!=wand::Hp1ProfileStatus::ok)return false;
    CreatureRuntime result;
    result.frame.start=start;result.frame.yaw=yaw;
    for(const auto& a:census.actors)if(IsCreatureDirectorClass(AsciiFold(a.qualified_class_name)))result.frame.placed_z.emplace(a.actor_reference,a.location_unreal.z);
    std::map<std::int32_t,std::uint8_t> zones;
    if(topology)zones=CreatureZoneIndex(*topology);
    std::string error;
    if(!creature_sys::LoadCreatureCensus(census,result.census,topology?&zones:nullptr,&error)){
        HPVR_LOGE("[hpvr.quest.creatures] status=CENSUS_REJECTED error=%s",error.c_str());return false;
    }
    // Tut1Gnome stays on the castle gnome controller (beans, stun, checkpoint)
    // that maps 1/3/5 use, without the hide phase.
    for(const auto& g:result.census.gnomes)result.census.class_of.erase(g.actor);
    result.census.gnomes.clear();
    // One owner per actor class (quest_creature_owners.h): on
    // campaign row `owner_row` every class a map controller owns leaves the
    // director. Lev2_fire1 (row 12): fire1::Level owns the FireCrabs and the
    // ZoneInfo pain zones (FIRE1_PIT); the director keeps tentacula, doxies and
    // BlockAll. Rows 6, 7 and 15 keep their whole census (unchanged
    // fingerprint). Without a row (cook verify, census tests) nothing is removed.
    if(owner_row)(void)creature_sys::FilterCreatureCensusForMap(result.census,owner_row->map_id);
    const auto director_owns=[&](std::string_view cls){
        return !owner_row||creature_sys::CreatureOwnerOf(owner_row->map_id,cls)==creature_sys::CreatureOwner::director;};
    // A creatures-only row (Lev3_Troll) keeps its Triggers on its own controller.
    const bool hazards=!owner_row||!HasDirectorCreaturesOnly(owner_row->map_id);
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(hazards&&cls=="engine.trigger")
            if(const float period=SerializedFloat(a,"repeattriggertime",0,0);period>0&&period<3600)result.repeat_triggers.emplace(a.actor_reference,period);
    }
    for(const auto& b:result.census.blockers)
        if(const auto parent=attachments.find(b.actor);parent!=attachments.end())result.blocker_movers.emplace(b.actor,parent->second);
    // Every controlled creature needs its draw: a census actor the cast gate
    // left out would be simulated invisibly.
    for(const auto& [actor,cls]:result.census.class_of){
        if(cls=="hog2.devilssnareencounter"||!IsCreatureDirectorClass(cls))continue;
        if(std::ranges::find(cast,actor,&CharacterDraw::actor_reference)==cast.end()){
            HPVR_LOGE("[hpvr.quest.creatures] status=DRAW_MISSING actor=%d class=%s",actor,cls.c_str());return false;
        }
    }
    for(const auto& draw:cast){
        const auto cls=AsciiFold(draw.class_name);
        if(!IsCreatureDirectorClass(cls)||result.clips.contains(cls)||!director_owns(cls))continue;
        if(auto table=CreatureClipsFor(cast,cls);!table.seconds.empty())result.clips.emplace(cls,std::move(table));
    }
    // The NoThorns 'wither' times the director's Withering phase (max(1 s, clip)).
    if(const auto bushes=result.clips.find(bush_wither::kBushClass);bushes!=result.clips.end()&&!bushes->second.seconds.contains(bush_wither::kWitherClip))
        for(const auto& b:result.census.bushes){
            const auto v=std::ranges::find(cast,bush_wither::VariantReference(b.actor),&CharacterDraw::actor_reference);
            if(v==cast.end())continue;
            if(const auto clip=v->clips.find(std::string(bush_wither::kWitherClip));clip!=v->clips.end()){
                bushes->second.seconds.emplace(std::string(bush_wither::kWitherClip),clip->second.duration);break;}
        }
    result.seed=static_cast<std::uint32_t>(result.census.class_of.size()*2654435761U)|1U;
    if(!result.director.Load(result.census,result.seed))return false;
    for(const auto& [cls,table]:result.clips)result.director.SetClips(cls,table);
    result.saved=result.director.Serialize();
    HPVR_LOGI("[hpvr.quest.creatures] status=READY snares=%zu bushes=%zu doxies=%zu tentacula=%zu damage_events=%zu pain_zones=%zu repeat_triggers=%zu blockers=%zu riders=%zu",
        result.census.snares.size(),result.census.bushes.size(),result.census.doxies.size(),result.tentacula(),
        result.census.special_damage.size(),result.census.pain_zones.size(),result.repeat_triggers.size(),result.census.blockers.size(),
        result.blocker_movers.size());
    output=std::move(result);return true;
}

// Checkpoint kind letter of a director-owned actor (CreatureDirector::Serialize).
inline char CreatureSaveKind(std::string_view cls){
    if(cls=="hub2.spikybush")return 'B';
    if(cls=="hog2.doxie1")return 'D';
    if(cls=="hog2.firecrab")return 'C';
    return 0;
}
// Actors a director state string names as finished: the snare win ('S')
// stands for every DevilsSnareEncounter, the others name their actor.
std::vector<std::int32_t> CreatureSavedActors(const CreatureRuntime& c,std::string_view state){
    std::vector<std::int32_t> actors;
    std::istringstream in{std::string(state)};std::string token;
    for(unsigned i=0;in>>token;++i){
        if(i<3||token.size()<2)continue;
        if(token[0]=='S'){for(const auto& e:c.census.encounters)actors.push_back(e.actor);continue;}
        try{actors.push_back(std::stoi(token.substr(1)));}catch(...){}
    }
    return actors;
}
// Rebuilds the director from the census and replays what the checkpoint
// remembers (activated_events): won snares, withered bushes, gone doxies and
// crabs. Mid-fight state restarts from the authored placement, like retail.
bool RestoreCreatures(CreatureRuntime& c,const std::vector<std::int32_t>& activated){
    const auto remembered=[&](std::int32_t ref){return std::ranges::binary_search(activated,ref);};
    if(!c.director.Load(c.census,c.seed))return false;
    for(const auto& [cls,table]:c.clips)c.director.SetClips(cls,table);
    const auto fresh=c.director.Serialize();  // "CR1 <fingerprint> 0"
    std::istringstream head(fresh);std::string magic,fingerprint;head>>magic>>fingerprint;
    std::vector<std::string> tokens;
    if(std::ranges::any_of(c.census.encounters,[&](const auto& e){return remembered(e.actor);}))tokens.push_back("S0");
    for(const auto& [actor,cls]:c.census.class_of)
        if(const char kind=CreatureSaveKind(cls);kind&&remembered(actor))tokens.push_back(kind+std::to_string(actor));
    std::string state=magic+" "+fingerprint+" "+std::to_string(tokens.size());
    for(const auto& t:tokens)state+=" "+t;
    c.repeat_timers.clear();c.pending_pit_death=c.pending_kill=false;c.sounds.clear();c.targetable.clear();
    c.withers_shown.clear();c.withers_restored=true;
    const bool ok=c.director.Restore(state);c.saved=c.director.Serialize();
    return ok;
}

// The cutscene flag MapEventGraph actor_trigger passes to the director. A
// damaging SpecialEvent always emits (the director would drop it during a
// cutscene); AdvanceChallengeCreatures defers the damage or pit death until
// the cutscene ends.
inline bool CreatureTriggerCutscene(const CreatureRuntime& c,std::int32_t reference,bool cutscene){
    return cutscene&&!c.director.special_damage().Owns(reference);
}

// Trigger RepeatTriggerTime (the snare-room Trigger3: RepeatTriggerTime 5,
// ReTriggerDelay 5). Call once per tick before graph.Advance(step), after the
// tick's entry touches. An accepted touch shows as a new node.ready_at
// (ready_at = clock + ReTriggerDelay); it re-arms the timer, so repeats are
// anchored to the last accepted activation like Trigger.Timer. Leaving the
// trigger does not cancel the timer: when it fires with Harry outside it
// stops. A touch the graph still rejects (clock rounding against
// ReTriggerDelay) retries on the next tick instead of waiting a period.
template<class InsideFn>
void AdvanceCreatureRepeatTriggers(CreatureRuntime& c,MapEventGraph& graph,float step,bool cutscene,const InsideFn& inside){
    for(const auto& [reference,period]:c.repeat_triggers){
        const auto* node=graph.Find(reference);if(!node)continue;
        auto& t=c.repeat_timers[reference];
        const auto accepted=[&]{const bool changed=node->ready_at!=t.seen_ready;t.seen_ready=node->ready_at;return changed;};
        if(t.armed)t.since+=step;
        if(accepted()){t.armed=true;t.since=0;}
        if(!t.armed||cutscene||t.since+1e-6<period)continue;
        if(!inside(reference)){t.armed=false;continue;}
        (void)graph.Touch(reference);
        if(accepted()){t.since=0;continue;}
        // Inactive or spent: Trigger.Timer keeps timing every RepeatTriggerTime.
        if(!node->active||node->consumed)t.since=0;
    }
}

// TreeBlocker follows the mover its AttachTag names (MoveTheBlockPlayer).
void UpdateCreatureBlockerRiders(CreatureRuntime& c,const std::vector<DoorDraw>& doors){
    for(const auto& [actor,mover]:c.blocker_movers){
        const auto door=std::ranges::find(doors,mover,&DoorDraw::actor_reference);if(door==doors.end())continue;
        const auto config=std::ranges::find(c.census.blockers,actor,&creature_sys::BlockerConfig::actor);if(config==c.census.blockers.end())continue;
        const auto moved=c.frame.ToUnreal(MoverPoint(*door,c.frame.ToScene(config->position)));
        (void)c.director.blockers().SetOffset(actor,creature_sys::Sub(moved,config->position));
    }
}
// BlockPlayer/BlockAll push Harry's capsule out (players only: spells and
// sight lines pass, as in retail). Returns the scene displacement.
std::array<float,3> ResolveCreatureBlockers(const CreatureRuntime& c,const std::array<float,3>& body){
    auto centre=c.frame.ToUnreal(body);const auto before=centre;
    if(!c.director.blockers().ResolvePlayer(centre,kPlayerCapsuleRadiusMeters/kMetersPerUnrealUnit,
        kPlayerCapsuleHalfHeightMeters/kMetersPerUnrealUnit))return {};
    return SubtractVector(c.frame.ToScene(centre),c.frame.ToScene(before));
}

// SpikyBushNoThorns: called by PoseCreatures right after
// ApplyCreaturePoses (before the 'no wither clip -> hide' pass), so the
// original's enabled flag is still the pose's visibility (or the cutscene's for
// scripted actors, which keep whichever of the pair was showing). A withering/withered director bush shows its cooked
// no-thorns variant (if the row cooks one) at the original's placement and
// hides the original; the variant never collides (retail SpikyBushNoThorns).
// Stateless per tick: a bush restored Withered (checkpoint/continue) shows the
// variant on its first pose at the last frame of 'wither'.
void ShowCreatureMeshVariants(CreatureRuntime& c,const std::vector<creature_sys::Pose>& poses,std::vector<CharacterDraw>& draws){
    for(const auto& bush:c.director.bushes().bushes()){
        const bool wilted=bush.phase==creature_sys::SpikyPhase::Withering||bush.phase==creature_sys::SpikyPhase::Withered;
        const auto ref=gameplay_visuals::MeshVariantReference(bush.config.actor,0);
        const auto variant=std::ranges::find(draws,ref,&CharacterDraw::actor_reference);
        if(variant==draws.end())continue;
        const auto original=std::ranges::find(draws,bush.config.actor,&CharacterDraw::actor_reference);
        if(original==draws.end()||!wilted){variant->enabled=false;continue;}
        const bool posed=std::ranges::find(poses,bush.config.actor,&creature_sys::Pose::actor)!=poses.end();
        if(!(original->enabled||(!posed&&variant->enabled))){variant->enabled=false;continue;}
        if(!variant->enabled){
            // First tick shown: start 'wither' where the bush is in it (a restored, fully withered bush shows its last frame).
            if(const auto clip=variant->clips.find("wither");clip!=variant->clips.end()){
                variant->active_clip="wither";variant->animation_loop=false;
                variant->animation_time=bush.phase==creature_sys::SpikyPhase::Withered?clip->second.duration
                    :std::clamp(bush.phase_time,0.0F,clip->second.duration);
            }
        }
        variant->cutscene_offset=original->cutscene_offset;
        variant->yaw=original->yaw;variant->desired_yaw=original->desired_yaw;
        variant->enabled=true;variant->collision_disabled=true;
        original->enabled=false;
    }
}

// Applies director poses to the draws. Actors a running cutscene animates keep
// the cutscene's placement; a withered spiky bush whose mesh has no 'wither'
// (SpikyBushNoThorns is a separate mesh) hides once it has wilted. Where
// the cook added its NoThorns draw (kMapBushWitherMesh), KillMaimDestroy shows
// that draw instead: same placement, 'wither' once, no collision, no target.
bool ShowBushWither(CreatureRuntime& c,std::vector<CharacterDraw>& draws,const CharacterDraw& bush){
    const auto v=std::ranges::find(draws,bush_wither::VariantReference(bush.actor_reference),&CharacterDraw::actor_reference);
    if(v==draws.end())return false;
    const auto clip=v->clips.find(std::string(bush_wither::kWitherClip));
    if(clip==v->clips.end())return false;
    v->cutscene_offset=bush.cutscene_offset;v->yaw=bush.yaw;v->desired_yaw=bush.desired_yaw;
    v->collision_disabled=true;v->animation_loop=false;
    if(c.withers_shown.insert(bush.actor_reference).second||v->active_clip!=clip->first){
        v->active_clip=clip->first;v->animation_time=bush_wither::WitherStartTime(c.withers_restored,clip->second.duration);}
    v->enabled=true;
    return true;
}
void PoseCreatures(CreatureRuntime& c,std::vector<CharacterDraw>& draws,const std::set<std::int32_t>& scripted){
    auto poses=c.director.Poses();
    c.targetable.clear();
    std::erase_if(poses,[&](const auto& pose){return scripted.contains(pose.actor);});
    for(const auto& pose:poses)if(pose.visible&&pose.targetable)c.targetable.insert(pose.actor);
    (void)ApplyCreaturePoses(c.frame,poses,draws);
    ShowCreatureMeshVariants(c,poses,draws);  // cooked SpikyBushNoThorns variants (keyed on the pose's visibility)
    for(const auto& bush:c.director.bushes().bushes()){
        if(bush.phase!=creature_sys::SpikyPhase::Withered&&bush.phase!=creature_sys::SpikyPhase::Withering){
            // An armed bush (fresh load, restore to before the burn) hides its NoThorns draw.
            if(const auto v=std::ranges::find(draws,bush_wither::VariantReference(bush.config.actor),&CharacterDraw::actor_reference);v!=draws.end()){
                v->enabled=false;c.withers_shown.erase(bush.config.actor);}
            continue;
        }
        const auto draw=std::ranges::find(draws,bush.config.actor,&CharacterDraw::actor_reference);
        if(draw==draws.end()||draw->clips.contains("wither"))continue;
        if(!scripted.contains(bush.config.actor)&&ShowBushWither(c,draws,*draw)){draw->enabled=false;draw->collision_disabled=true;}
        else if(bush.phase==creature_sys::SpikyPhase::Withered)draw->enabled=false;
    }
    c.withers_restored=false;
}
bool CreatureSpellTarget(const CreatureRuntime& c,std::int32_t reference){return c.targetable.contains(reference);}
bool CreatureOwned(const CreatureRuntime& c,std::int32_t reference){
    const auto cls=c.census.class_of.find(reference);
    return cls!=c.census.class_of.end()&&IsCreatureDirectorClass(cls->second);
}

// GestureSpell -> Engine.Actor.ESpellType for the director's spell routing.
inline creature_sys::Spell CreatureSpellOf(GestureSpell spell){
    switch(spell){
    case GestureSpell::Flipendo:return creature_sys::Spell::Flipendo;
    case GestureSpell::Alohomora:return creature_sys::Spell::Alohomora;
    case GestureSpell::Wingardium:return creature_sys::Spell::WingardiumLeviosa;
    case GestureSpell::Incendio:return creature_sys::Spell::Incendio;
    default:return creature_sys::Spell::None;
    }
}

