// Lev3_Dungeon scene adapter. Bridges the portable dungeon layer (hpvr/quest_dungeon.h, Unreal
// units) and the scene's local metres: builds its per-frame inputs from doors, Wingardium blocks
// and the player body, and applies its requests to the challenge runtime. Pure functions over
// explicit state, so host tests can drive it.
struct DungeonScene {
    dungeon::Layout layout;
    dungeon::Runtime runtime, initial;
    std::array<float,3> source_origin{};
    float source_yaw=0;
    std::vector<std::int32_t> zone_actors;
    // TriggerControl requests waiting for the challenge effect reducer.
    std::vector<MapEventEffect> queued;
    // Walkers the previous frame's cutscene captured: synced once more on
    // the frame the scene ends, so the last MOVETO step is kept.
    std::set<std::int32_t> captured_last;
    // baseChar speech per cast actor: Emotes[] (DoEmote), CutTalkAnim and
    // the "(Name)" of each BumpLines entry keyed by its folded dialogue id.
    struct Speaker{std::vector<emotes::Emote> emotes;std::string cut_talk;std::map<std::string,std::string> bump_emote;};
    std::map<std::int32_t,Speaker> speakers;
    bool active=false;
};
// The clip baseChar loops while it speaks: Emotes[name].LoopAnim (else
// StartAnim) for "(name)", else CutTalkAnim. Empty when the actor authors neither.
std::string DungeonSpeechClip(const DungeonScene& d,std::int32_t actor,std::string_view emote_name){
    const auto found=d.speakers.find(actor);if(found==d.speakers.end())return {};
    if(!emote_name.empty())if(const auto* e=emotes::FindEmote(found->second.emotes,emote_name)){
        if(!e->loop.empty())return e->loop;
        if(!e->start.empty())return e->start;
    }
    return found->second.cut_talk;
}
// BumpLines "(Talk) <snape_new_2>": the emote clip of the line `voice` plays.
std::string DungeonBumpClip(const DungeonScene& d,std::int32_t actor,std::string_view voice){
    const auto found=d.speakers.find(actor);if(found==d.speakers.end())return {};
    const auto line=found->second.bump_emote.find(emotes::Fold(voice));
    return DungeonSpeechClip(d,actor,line==found->second.bump_emote.end()?std::string_view{}:std::string_view(line->second));
}
struct DungeonFrame {
    unsigned damage=0;       // Baron contact: the scene's hurt window applies
    unsigned zone_damage=0;  // PainTimer ticks of a typed pain zone: applied every time
    bool pit_death=false;    // feet entered a 'ZonePain' zone (Harry.hit_InstantPitDeath)
    int house_delta=0;
    bool grid_reset=false;
    std::vector<dungeon::CollectResult> collected;
    std::vector<std::int32_t> collected_actors;
    std::optional<std::array<float,3>> relocation;  // local body centre
    std::optional<std::string> travel;
};
// Local (metres, player-start frame) <-> Unreal, the inverse of ActorLocalPosition.
std::array<float,3> DungeonUnrealDelta(const DungeonScene& d,const std::array<float,3>& local){
    const auto w=RotateYaw(local,-d.source_yaw);
    return {-w[2]/kMetersPerUnrealUnit,w[0]/kMetersPerUnrealUnit,w[1]/kMetersPerUnrealUnit};
}
std::array<float,3> DungeonToUnreal(const DungeonScene& d,const std::array<float,3>& local){
    const auto w=AddVector(RotateYaw(local,-d.source_yaw),d.source_origin);
    return {-w[2]/kMetersPerUnrealUnit,w[0]/kMetersPerUnrealUnit,w[1]/kMetersPerUnrealUnit};
}
std::array<float,3> DungeonToLocal(const DungeonScene& d,const std::array<float,3>& u){
    const std::array<float,3> package{u[1]*kMetersPerUnrealUnit,u[2]*kMetersPerUnrealUnit,-u[0]*kMetersPerUnrealUnit};
    return RotateYaw(SubtractVector(package,d.source_origin),d.source_yaw);
}
[[maybe_unused]] bool LoadDungeonScene(const wand::Hp1ActorVisualCensus& census,const wand::Hp1BspTopology& topology,
    const hpvr_hp1_player_start_report& start,float yaw,DungeonScene& output){
    DungeonScene result;
    if(!dungeon::LoadLayout(census,result.layout)||!result.runtime.Load(result.layout))return false;
    result.initial=result.runtime;
    result.source_origin={start.position_m[0],start.position_m[1],start.position_m[2]};
    result.source_yaw=yaw;
    result.zone_actors.assign(topology.zone_actor_references.begin(),topology.zone_actor_references.end());
    for(const auto& a:census.actors){  // Emotes[], CutTalkAnim and BumpLines of the cast
        DungeonScene::Speaker speaker;speaker.emotes=emotes::CollectEmotes(a);
        for(const auto& p:a.serialized_properties){
            if(!p.text_value_serialized)continue;
            const auto key=emotes::Fold(p.name);
            if(key=="cuttalkanim")speaker.cut_talk=emotes::Fold(p.text_value);
            if(key!="bumplines")continue;
            const auto line=emotes::ParseEmoteLine(p.text_value);
            if(!line.line.empty())speaker.bump_emote[line.line]=line.name;
        }
        if(speaker.cut_talk=="breath")speaker.cut_talk="breathe";
        if(!speaker.emotes.empty()||!speaker.cut_talk.empty()||!speaker.bump_emote.empty())result.speakers.emplace(a.actor_reference,std::move(speaker));
    }
    result.active=true;
    HPVR_LOGI("[hpvr.quest.dungeon] status=READY walkers=%zu plates=%zu ingredients=%zu bridge=%d exit=%s",
        result.layout.characters.size(),result.layout.proximity.size(),result.layout.ingredients.size(),
        result.layout.bridge.cutscene,result.layout.exit.next_stem.c_str());
    output=std::move(result);
    return true;
}
// Graph actor_trigger effects reach GiveHousePoints, TriggerSetBaseCharOnPatrolPath,
// the Baron, TriggerWind and TriggerLight here; everything else is untouched.
[[maybe_unused]] void DungeonForwardEffects(DungeonScene& d,const std::vector<MapEventEffect>& effects){
    if(!d.active)return;
    for(const auto& effect:effects)(void)d.runtime.OnEffect(effect);
}
[[maybe_unused]] std::vector<MapEventEffect> DungeonDrainQueued(DungeonScene& d){
    auto result=std::move(d.queued);d.queued.clear();return result;
}
[[maybe_unused]] void DungeonCutsceneCommand(DungeonScene& d,std::int32_t scene,bool harry_track,std::string_view op,std::string_view argument){
    if(d.active)d.runtime.OnCutsceneCommand(scene,harry_track,op,argument);
}
// Cast of the active cutscene: every Cast/CastNScript actor it captures.
std::set<std::int32_t> DungeonCapturedCast(const DungeonScene& d,std::int32_t active_cutscene){
    std::set<std::int32_t> result;
    if(const auto* scene=active_cutscene?d.layout.Cutscene(active_cutscene):nullptr){
        for(const auto& [alias,actor]:scene->casts)if(actor)result.insert(actor);
        for(const auto actor:scene->cast_slots)if(actor)result.insert(actor);
    }
    return result;
}
// cinematic: Harry is captured (no damage, pickups or grid reset).
// active_cutscene: the playing HPBase.CutScene actor, 0 when none; only its
// cast stops patrolling, every other walker (the Baron included) keeps going.
// held: the walker speaking a bump line (0 = none) holds still.
[[maybe_unused]] DungeonFrame AdvanceDungeonScene(DungeonScene& d,ChallengeRuntime& c,ProgressSave& progress,std::vector<DoorDraw>& doors,
    const CharmsRuntime& charms,std::vector<CharacterDraw>& actors,const std::array<float,3>& body,float step,bool cinematic,
    std::int32_t active_cutscene,std::int32_t held=0){
    DungeonFrame frame;
    if(!d.active)return frame;
    dungeon::Inputs in;
    in.harry={DungeonToUnreal(d,body),kPlayerCapsuleRadiusMeters/kMetersPerUnrealUnit,kPlayerCapsuleHalfHeightMeters/kMetersPerUnrealUnit};
    in.cinematic=cinematic;
    if(cinematic)in.captured=DungeonCapturedCast(d,active_cutscene);
    // baseChar.DoEmote: a walker speaking a bump line is in state Emoting
    // (stops, turns to Harry) and resumes its patrol from there afterwards.
    if(held)in.captured.insert(held);
    {   // The interpreter moves captured cast through cutscene_offset; continue patrols from there.
        auto sync=in.captured;sync.insert(d.captured_last.begin(),d.captured_last.end());
        for(const auto actor:sync)for(const auto& a:actors)if(a.actor_reference==actor&&a.enabled)
            d.runtime.SyncPosition(actor,DungeonToUnreal(d,AddVector(a.base_origin,a.cutscene_offset)));
        d.captured_last=in.captured;
    }
    // Region / FootRegion / HeadRegion of the pawn (Pawn.PainTimer depth).
    const auto zone_actor=[&](std::array<float,3> at)->std::int32_t{
        const auto zone=c.zones.ZoneAt(at);return zone&&*zone<d.zone_actors.size()?d.zone_actors[*zone]:0;};
    in.harry_zone=zone_actor(in.harry.center);
    in.harry_foot_zone=zone_actor({in.harry.center[0],in.harry.center[1],in.harry.center[2]-in.harry.height+2});
    in.harry_head_zone=zone_actor({in.harry.center[0],in.harry.center[1],in.harry.center[2]+in.harry.height*.8F});
    for(const auto& block:d.layout.grid_blocks)for(const auto& door:doors)if(door.actor_reference==block.actor&&door.grid)
        in.grid_positions[block.actor]=AddVector(block.shape.center,DungeonUnrealDelta(d,door.grid_offset));
    for(const auto& block:d.layout.levitation_blocks)if(const auto found=charms.blocks.find(block.actor);found!=charms.blocks.end())
        in.levitation_positions[block.actor]=AddVector(block.shape.center,DungeonUnrealDelta(d,found->second.offset));
    const auto out=d.runtime.Advance(step,in);
    for(const auto& tag:out.dispatch)(void)c.graph.Dispatch(tag);
    d.queued.insert(d.queued.end(),out.mover_effects.begin(),out.mover_effects.end());
    frame.damage=out.damage;
    frame.zone_damage=out.zone_damage;
    frame.pit_death=out.pit_death;
    frame.grid_reset=out.grid_reset;
    if(out.grid_reset)for(auto& door:doors)if(door.grid){
        // GridResetTrigger.Activate -> InstantReset on every GridMover.
        door.grid_offset=door.grid_target={0,0,0};door.completion_sent=true;c.collision_dirty=true;
    }
    if(!cinematic)for(const auto actor:d.runtime.TouchedIngredients(in.harry))if(auto got=d.runtime.Collect(actor)){
        // Engine.Decoration.Destroyed fires the pickup's Event (GotMolly, GotWiggentreeBark).
        (void)c.graph.Signal(actor);c.checkpoint_pending=true;
        frame.collected.push_back(*got);frame.collected_actors.push_back(actor);
    }
    // Ingredients are ChallengeProps: ChallengePropDrawRange hides an activated one.
    // Re-remembered every frame so a restored dungeon bank also hides its pickups.
    for(const auto& ingredient:d.layout.ingredients)if(d.runtime.Collected(ingredient.actor))RememberChallengeEvent(progress,ingredient.actor);
    for(const auto& pose:d.runtime.Poses())if(!in.captured.contains(pose.actor))for(auto& a:actors)if(a.actor_reference==pose.actor&&a.enabled){
        a.cutscene_offset=SubtractVector(DungeonToLocal(d,pose.position),a.base_origin);
        // Same heading convention as the cutscene MOVETO walker: atan2(x,z) of the local direction.
        const auto origin=DungeonToLocal(d,{0,0,0});
        const auto facing=SubtractVector(DungeonToLocal(d,{std::cos(pose.yaw),std::sin(pose.yaw),0}),origin);
        a.desired_yaw=std::atan2(facing[0],facing[2]);
        if(a.clips.contains(pose.anim)&&a.active_clip!=pose.anim){a.active_clip=pose.anim;a.animation_time=0;a.animation_loop=true;}
    }
    frame.house_delta=d.runtime.DrainHousePointDelta();
    if(const auto landing=d.runtime.DrainRelocation()){
        // CutMark9 is where the cutscene places Harry's centre.
        frame.relocation=DungeonToLocal(d,*landing);
    }
    frame.travel=d.runtime.DrainTravel();
    return frame;
}
// Applies a frame's hazards to Harry. The ZonePain pit death is immediate, typed
// pain-zone ticks (once a second, as PainTimer) always land, and only the
// Baron's contact damage waits for the 1.2 s hurt window.
enum class DungeonHurt{none,hurt,pit_death,dead};
DungeonHurt ApplyDungeonDamage(const DungeonFrame& frame,ChallengeRuntime& c,ProgressSave& p,bool cinematic){
    if(cinematic)return DungeonHurt::none;
    if(frame.pit_death)return DungeonHurt::pit_death;
    unsigned damage=frame.zone_damage;
    if(frame.damage&&c.hurt_time<=0){damage+=frame.damage;c.hurt_time=1.2F;}
    if(!damage)return DungeonHurt::none;
    p.health-=std::min(p.health,campaign_flow::HealthLoss(damage));c.checkpoint_pending=true;
    return p.health?DungeonHurt::hurt:DungeonHurt::dead;
}
