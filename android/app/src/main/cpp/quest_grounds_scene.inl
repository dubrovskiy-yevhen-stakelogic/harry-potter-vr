// Hogwarts grounds controllers. Configuration is read from the owned level;
// private script extracts are reference material, never distributed data.
struct GroundsPatrolPoint {
    std::int32_t reference=0,next=0;
    std::array<float,3> position{};
    float wait=0;
    std::string event,animation; // EventToSend and PauseAnim, as baseChar reads them.
    std::string link_tag;
    float look_yaw=0;
    bool use_look=false,orient_spline=false;
    std::int32_t previous=0;patrol_spline::Tangent tangent{};  // frayspline, only read by fray walkers
};
struct GroundsWalker {
    std::int32_t actor=0,first=0,target=0,last=0;
    std::string tag,walk,link_tag;
    float speed=1.46F,wait=0,stun_time=1.5F,elapsed=0,trail_life=2;
    float radius=.3F,height=.25F,trail_timer=0,sound_timer=3;
    std::array<float,3> last_trail{};
    unsigned phase=0;
    bool snail=false,initial_active=false,active=false;
    bool fray=false;float leg=-1;  // bUseFraySplines; progress on the leg, -1 = just begun
};
struct GroundsPlant {
    std::int32_t actor=0;
    bool head=false;
    float scale=1,radius=.6F,elapsed=0,clock=0,start_delay=1,attack_time=1,extend=1.1F;
    float mouth_distance=1.1F,mouth_radius=.2F,idle_distance=.15F,idle_radius=.3F,turn_limit=kTau/18;
    float authored_yaw=0;
    unsigned damage=5,timing=0;
    bool lunging=false,hit_checked=false;
    std::array<std::array<float,2>,6> timings{};
    // HandleIncendioSpell (Hog2.VenomousTent1/2). eVTType 1 (large) stuns,
    // 0 (small) wilts; a VT1 forwards to VT2s sharing VT_1_2_LinkName, or to
    // every VT2 within fAffectVT2sInThisRange when it has no link name.
    bool large=false;
    std::string link,event;
    float affect_range=60*kMetersPerUnrealUnit,wilt_time=3,wilt_max=6,stun_time=3,stun_max=8;
    float burnt=0;          // Remaining wilt/stun seconds; no lunge or damage meanwhile.
    bool hit_once=false;    // First hit sends Event once (VT2 SendTrigger).
    bool idle=false;        // Triggered VT2: bGotoIdleState, no more lunges.
};
struct GroundsTrail {std::array<float,3> position{};float remaining=0;};
struct GroundsRuntime {
    ReturnMetadata sale;
    std::map<std::int32_t,GroundsPatrolPoint> points;
    std::vector<GroundsWalker> walkers;
    std::vector<GroundsPlant> plants;
    std::map<std::int32_t,std::pair<std::string,std::int32_t>> patrol_triggers;
    std::vector<GroundsTrail> trails;
    std::map<std::int32_t,std::pair<std::int32_t,std::int32_t>> reroutes;
    std::vector<std::pair<std::string,std::array<float,3>>> sounds;
    std::vector<std::int32_t> sound_actors;  // emitter of sounds[i] (effect-mixer source)
    std::map<std::int32_t,std::size_t> speech_next;
    std::map<std::int32_t,std::vector<std::string>> speech_clips;
    std::map<std::int32_t,std::vector<std::array<std::string,2>>> speech_moves;  // Emotes[] StartAnim / StopAnim beside speech_clips
    std::map<std::int32_t,std::string> idle_clips;
    // First speaker of each cutscene (lower-case object name), derived from
    // the authored tracks, faced before any line is waiting.
    std::map<std::string,std::int32_t> scene_speakers;
    std::string opening_scene_name;
    std::string hurt_sound; // Played by the caller only when the hazard really hurts.
    unsigned noise=0;
    // HF3 only (set by the row-10 loader): a blocked walker slides along the
    // blocker and a bUseLookDir pause snaps to the look heading. Shipped map 5 keeps freeze-in-breathe.
    bool slide_blocked=false;
    // kMapGroundsSnails rows only (set by LoadGroundsSnails): Snail.touch on Harry sets
    // bGoBackToLastNavPoint, so after the stun moveLoop heads to LastNavP. Shipped map 5 keeps its target.
    bool touch_reverses=false;
};
// baseChar.FindClosestPatrolPoint: nearest point to the pawn, skipping the
// previous and current points and honouring the pawn's PatrolPointLinkTag.
std::int32_t ClosestGroundsPatrolPoint(const GroundsRuntime& s,const std::array<float,3>& position,
    std::int32_t last,std::int32_t current,const std::string& link_tag){
    std::int32_t best=0;float distance=std::numeric_limits<float>::infinity();
    for(const auto& [ref,p]:s.points){
        if(ref==last||ref==current||(!link_tag.empty()&&p.link_tag!=link_tag))continue;
        const auto d=SubtractVector(p.position,position);const float squared=DotVector(d,d);
        if(squared<distance){distance=squared;best=ref;}
    }
    return best;
}
// Snail.stateStunned picks snail_ouch1 or snail_ouch2 at random.
const char* GroundsStunSound(GroundsRuntime& s){return s.noise++%2?"snail_ouch2":"snail_ouch1";}
// PatrolPoint bUseLookDir heading (retail TurnTo(Location+200*vector(Rotation))).
// The walker writes yaw=atan2(delta.x,delta.z) in the local frame, so map the
// Unreal direction vector the way ActorLocalPosition maps positions
// ((x,y)->(y,-x), then the start yaw) instead of adding Rotation.Yaw to yaw.
[[maybe_unused]] float GroundsLookYaw(std::int32_t yaw_units,float start_yaw){
    const float t=static_cast<float>(yaw_units)*kTau/65536.0F;
    const auto d=RotateYaw({std::sin(t),0,-std::cos(t)},start_yaw);
    return std::atan2(d[0],d[2]);
}
std::string GroundsClip(std::string name){
    name=AsciiFold(name);
    if(name=="breath")return "breathe";
    if(name=="trot")return "run";
    if(name=="talk")return "talk2";
    return name;
}
// Hog2.VenomousTent1 (root) / VenomousTent2 (head) authoring, shared by the
// grounds loader and the generic creature maps (Lev2_Inc_A on).
bool ParseGroundsPlant(const wand::Hp1ActorVisual& a,const CharacterDraw& actor,GroundsPlant& p){
    const auto named=[](std::string value){return value=="none"?std::string{}:value;};
    const auto cls=AsciiFold(a.qualified_class_name);
    p={};p.actor=a.actor_reference;p.head=cls=="hog2.venomoustent2";
    p.scale=a.draw_scale_serialized?a.draw_scale:1;p.authored_yaw=actor.base_yaw;
    p.radius=a.collision_radius_serialized?a.collision_radius*kMetersPerUnrealUnit:p.head?.05F:.6F;
    p.start_delay=SerializedFloat(a,"fstartdelay",0,1);p.clock=-p.start_delay;
    p.extend=SerializedFloat(a,"fheadextendtime",0,1.1F);
    p.mouth_distance=SerializedFloat(a,"fattackdistancetomouth",0,110)*kMetersPerUnrealUnit;
    p.mouth_radius=SerializedFloat(a,"fattackradiusfrommouth",0,20)*kMetersPerUnrealUnit;
    p.idle_distance=SerializedFloat(a,"fidleattackdistancetomouth",0,15)*kMetersPerUnrealUnit;
    p.idle_radius=SerializedFloat(a,"fidleradiusfrommouth",0,30)*kMetersPerUnrealUnit;
    for(const auto& prop:a.serialized_properties){
        const auto key=AsciiFold(prop.name);
        if(key=="timingdata"&&prop.value.size()==8){
            const auto index=std::max<std::int64_t>(0,prop.array_index);
            if(index>=6)return false;std::memcpy(p.timings[index].data(),prop.value.data(),8);
        }
        if(key=="degreerotaterange"&&prop.value.size()==4){int n=0;std::memcpy(&n,prop.value.data(),4);p.turn_limit=std::clamp(n,0,180)*kTau/360;}
        if(key=="ivtdamageamount"&&prop.value.size()==4)std::memcpy(&p.damage,prop.value.data(),4);
        if(key=="evttype"&&prop.value.size()==1)p.large=prop.value[0]==1;
    }
    p.link=named(AsciiFold(SerializedName(a,"vt_1_2_linkname")));p.event=named(AsciiFold(a.event));
    p.affect_range=SerializedFloat(a,"faffectvt2sinthisrange",0,60)*kMetersPerUnrealUnit;
    p.wilt_time=SerializedFloat(a,"wilttime",0,3);p.wilt_max=SerializedFloat(a,"wilttimemax",0,6);
    p.stun_time=SerializedFloat(a,"stuntime",0,3);p.stun_max=SerializedFloat(a,"stuntimemax",0,8);
    for(const float v:{p.affect_range,p.wilt_time,p.wilt_max,p.stun_time,p.stun_max})
        if(!std::isfinite(v)||v<0||v>100000)return false;
    if(p.head){const auto clip=actor.clips.find("attack");if(clip==actor.clips.end())return false;p.attack_time=clip->second.duration;}
    for(const auto& t:p.timings)if(!std::isfinite(t[0])||!std::isfinite(t[1])||t[0]<0||t[1]<0||t[1]>10)return false;
    return p.damage<=100&&p.scale>0&&p.scale<=10&&p.extend>=0&&p.mouth_radius>0;
}
// Counts come from the campaign row (Lev2_HogFront: 6 snails, 28 tentacula,
// merchant price 25). A zero count accepts what the census places, and a map
// without a merchant Fred simply has no sale.
inline constexpr QuestMapCensusCounts kHogwartsGroundsCounts=FindQuestMap(kHogwartsGroundsMapId)->counts;
bool LoadGroundsMetadata(const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,const std::vector<CharacterDraw>& cast,
    const std::vector<CollisionTriangle>& collision,GroundsRuntime& output,
    const QuestMapCensusCounts& counts=kHogwartsGroundsCounts,std::int32_t harry=0,
    bool require_opening_scene=true,  // Lev2_Fire2 has no bLevelLoadStarts scene
    bool snails_only=false){  // kMapGroundsSnails rows: Hog2.Snail walkers and their PatrolPoints only
    if(census.status!=wand::Hp1ProfileStatus::ok)return false;
    GroundsRuntime result;
    std::map<std::string,std::int32_t> names;
    std::map<std::string,std::int32_t> point_tags;
    for(const auto& a:census.actors){names.emplace(AsciiFold(a.object_name),a.actor_reference);
        if(AsciiFold(a.qualified_class_name)=="engine.patrolpoint")point_tags.emplace(AsciiFold(a.tag),a.actor_reference);}
    const auto find_name=[&](const std::string& name){const auto i=names.find(AsciiFold(name));return i==names.end()?0:i->second;};
    const auto named=[](std::string value){return value=="none"?std::string{}:value;};
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(cls=="engine.patrolpoint"){
            GroundsPatrolPoint p;p.reference=a.actor_reference;p.position=ActorLocalPosition(a,start,yaw);
            float floor=0;if(!FindPropGroundBelow(collision,p.position,&floor))return false;p.position[1]=floor;
            // PatrolPoint.InitNextPatrolPoint: a Nextpatrol Tag wins over the
            // object name, even when no PatrolPoint carries that Tag.
            if(const auto tag=named(SerializedName(a,"nextpatrol"));!tag.empty()){
                const auto found=point_tags.find(tag);p.next=found==point_tags.end()?0:found->second;
            }else p.next=find_name(SerializedName(a,"nextpatrol_objectname"));
            p.wait=SerializedFloat(a,"pausetime",0,0);p.event=named(SerializedName(a,"eventtosend"));
            p.animation=GroundsClip(named(SerializedName(a,"pauseanim")));p.link_tag=named(SerializedName(a,"patrolpointlinktag"));
            for(const auto& property:a.serialized_properties)
                if(AsciiFold(property.name)=="buselookdir"&&property.boolean_value_serialized)p.use_look=property.boolean_value;
                else if(AsciiFold(property.name)=="buseorientationforsplinetan"&&property.boolean_value_serialized)p.orient_spline=property.boolean_value;
            // PreBeginPlay only initialises lookdir for points that pause.
            p.use_look=p.use_look&&p.wait>0;
            // GroundsLookYaw is the same mapping of the authored Rotation.
            p.look_yaw=GroundsLookYaw(a.rotation_units[1],yaw);
            if(p.wait<0||!std::isfinite(p.wait))return false;
            result.points.emplace(p.reference,std::move(p));
        }
        if(cls=="hpbase.triggersetbasecharonpatrolpath"){
            const auto destination=find_name(SerializedName(a,"destpatrolpoint_objectname"));
            if(!destination||a.event.empty())return false;
            result.patrol_triggers.emplace(a.actor_reference,std::pair{AsciiFold(a.event),destination});
        }
        if(cls=="hpbase.reroutepatrolpointtrigger"){
            const auto source=find_name(SerializedName(a,"sourcepatrolpoint_objectname"));
            const auto destination=find_name(SerializedName(a,"destpatrolpoint_objectname"));
            if(source||destination){if(!source||!destination)return false;result.reroutes.emplace(a.actor_reference,std::pair{source,destination});}
        }
        if(cls=="tut1.tut1fred"&&!snails_only){
            for(const auto& p:a.serialized_properties){
                const auto name=AsciiFold(p.name);
                if(name=="merchant"&&p.boolean_value_serialized&&p.boolean_value)result.sale.merchant=a.actor_reference;
                if(name=="saleprice"&&p.value.size()==4){std::uint32_t n=0;std::memcpy(&n,p.value.data(),4);result.sale.sale_price=n;}
                if(name=="salescene")result.sale.sale_scene=AsciiFold(p.text_value);
            }
        }
        if(cls=="harrypotter.harry"&&(!harry||a.actor_reference==harry))result.sale.harry_actor=a.actor_reference;
        if(cls=="hpbase.cutscene")for(const auto& p:a.serialized_properties)
            if(AsciiFold(p.name)=="blevelloadstarts"&&p.boolean_value_serialized&&p.boolean_value){
                if(result.sale.opening_scene)return false;result.sale.opening_scene=a.actor_reference;
                result.opening_scene_name=AsciiFold(a.object_name);
            }
        const auto actor=std::ranges::find(cast,a.actor_reference,&CharacterDraw::actor_reference);
        if(actor==cast.end())continue;
        // A snails-only load leaves every other cast actor (walkers,
        // speakers, tentacula) to the row's own controllers (row 12: the director).
        if(snails_only&&cls!="hog2.snail")continue;
        const auto idle=GroundsClip(SerializedName(a,"idleanimname"));
        if(actor->clips.contains(idle))result.idle_clips.emplace(a.actor_reference,idle);
        std::map<std::int64_t,std::string> speech;std::map<std::int64_t,std::array<std::string,2>> moves;
        for(const auto& property:a.serialized_properties)if(AsciiFold(property.name)=="bumplines"&&property.text_value_serialized){
            const auto& line=property.text_value;
            if(line.find('<')==std::string::npos&&!line.starts_with("["))continue;
            const auto left=line.find('('),right=line.find(')');auto clip=GroundsClip(SerializedName(a,"cuttalkanim"));
            if(left!=std::string::npos&&right>left){ // "(standard)" is an Emotes[] key
                const auto table=emotes::CollectEmotes(a);const auto key=line.substr(left+1,right-left-1);
                const auto named=GroundsClip(emotes::TalkClip(table,key));
                if(actor->clips.contains(named))clip=named;
                if(const auto* emote=emotes::FindEmote(table,key);emote&&!emote->loop.empty()&&clip==named){
                    auto& move=moves[std::max<std::int64_t>(0,property.array_index)];
                    if(emote->start!=emote->loop&&actor->clips.contains(emote->start))move[0]=emote->start;
                    if(emote->stop!=emote->loop&&actor->clips.contains(emote->stop))move[1]=emote->stop;}}
            speech[std::max<std::int64_t>(0,property.array_index)]=clip;
        }
        for(const auto& [index,clip]:speech){result.speech_clips[a.actor_reference].push_back(clip);result.speech_moves[a.actor_reference].push_back(moves[index]);}
        if(cls=="hog2.snail"||(cls.starts_with("hub2.")&&cls!="hub2.spikybush")||cls=="tut1.tut1hermione"){  // bushes run in Fire2Runtime
            GroundsWalker w;w.actor=a.actor_reference;w.tag=AsciiFold(a.tag);w.snail=cls=="hog2.snail";
            w.first=find_name(SerializedName(a,"firstpatrolpointobjectname"));w.target=w.first;
            w.walk=GroundsClip(SerializedName(a,"walkanimname"));
            if(w.walk.empty())w.walk=w.snail?"breathe":"walk";
            if(!actor->clips.contains(w.walk))w.walk=w.snail?"breathe":actor->clips.contains("run")?"run":"walk";
            w.speed=SerializedFloat(a,"groundspeed",0,w.snail?110:146)*kMetersPerUnrealUnit;
            w.stun_time=SerializedFloat(a,"fstuntime",0,1.5F);
            w.trail_life=SerializedFloat(a,"fsnailtraillife",0,2);
            w.radius=a.collision_radius_serialized?a.collision_radius*kMetersPerUnrealUnit:.3F;
            w.height=a.collision_height_serialized?a.collision_height*kMetersPerUnrealUnit:.25F;
            for(const auto& p:a.serialized_properties)if(AsciiFold(p.name)=="bfollowpatrolpoints"&&p.boolean_value_serialized)w.active=p.boolean_value;
                else if(AsciiFold(p.name)=="busefraysplines"&&p.boolean_value_serialized)w.fray=p.boolean_value;
            w.initial_active=w.active;w.last_trail=actor->base_origin;w.sound_timer=3+float(a.actor_reference%501)*.01F;
            if((w.active&&!w.first)||!std::isfinite(w.speed)||w.speed<=0||w.speed>10||w.stun_time<0||w.stun_time>120||w.trail_life<0||w.trail_life>30)return false;
            if(w.snail)for(const auto* clip:{"idlefast","idle2stun","stun2idle"})if(!actor->clips.contains(clip))return false;
            result.walkers.push_back(std::move(w));
        }
        if(cls=="hog2.venomoustent1"||cls=="hog2.venomoustent2"){
            GroundsPlant p;if(!ParseGroundsPlant(a,*actor,p))return false;
            result.plants.push_back(p);
        }
    }
    for(const auto& [id,p]:result.points)if(p.next&&!result.points.contains(p.next))return false;
    for(const auto& [id,p]:result.points)if(p.next)result.points.at(p.next).previous=id;
    for(auto& [id,p]:result.points){
        const std::array<float,3> look{std::sin(p.look_yaw),0,std::cos(p.look_yaw)};
        p.tangent=patrol_spline::TangentAt(p.position,p.previous?&result.points.at(p.previous).position:nullptr,
            p.next?&result.points.at(p.next).position:nullptr,p.orient_spline?&look:nullptr);
    }
    for(auto& w:result.walkers){if(w.target&&!result.points.contains(w.target))return false;
        w.last=w.target;if(w.target)w.link_tag=result.points.at(w.target).link_tag;}
    // Per-map census expectations (a zero count takes the census; grounds_opening_scene=false admits
    // Fire2's missing scene).
    grounds_profile::GroundsCensusSummary summary;
    summary.snails=static_cast<unsigned>(std::ranges::count_if(result.walkers,[](const auto& w){return w.snail;}));
    summary.plants=static_cast<unsigned>(result.plants.size());
    summary.merchant=result.sale.merchant!=0;summary.merchant_price=result.sale.sale_price;
    summary.sale_scene=!result.sale.sale_scene.empty();summary.opening_scene=result.sale.opening_scene!=0;summary.harry=result.sale.harry_actor!=0;
    auto expected=counts;  // Lev2_Fire2 has no bLevelLoadStarts scene
    if(!require_opening_scene)expected.grounds_opening_scene=false;
    if(!grounds_profile::AcceptGroundsCensus(summary,expected))return false;
    output=std::move(result);return true;
}
// kMapGroundsSnails rows (Lev2_fire1): the row's Hog2.Snail
// walkers and the PatrolPoint graph, counted against counts.grounds_snails.
// No opening scene, merchant, other walker or tentacula is read; those stay
// with the row's own controllers.
bool LoadGroundsSnails(unsigned map_id,const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,const std::vector<CharacterDraw>& cast,
    const std::vector<CollisionTriangle>& collision,GroundsRuntime& output,std::int32_t harry){
    if(!HasGroundsSnails(map_id))return false;
    GroundsRuntime result;
    if(!LoadGroundsMetadata(census,start,yaw,cast,collision,result,QuestMapCounts(map_id),harry,false,true))return false;
    if(!result.plants.empty()||std::ranges::any_of(result.walkers,[](const auto& w){return !w.snail;}))return false;
    result.touch_reverses=true;
    output=std::move(result);return true;
}
// Snail.TakeSpellEffect: only spellFlip (HandleFlipSpell ->
// stateStunned) reacts; another spell neither stuns the snail nor sends its
// Event (eVulnerableToSpell 13, SPELL_Flipendo; fire2::SpellAffects agrees).
bool GroundsSnailIgnoresSpell(const GroundsRuntime& runtime,std::int32_t reference,GestureSpell spell){
    return spell!=GestureSpell::Flipendo&&std::ranges::any_of(runtime.walkers,[&](const auto& w){return w.snail&&w.actor==reference;});
}
bool TriggerGroundsPatrol(GroundsRuntime& runtime,std::int32_t reference){
    if(const auto r=runtime.reroutes.find(reference);r!=runtime.reroutes.end()){runtime.points.at(r->second.first).next=r->second.second;return true;}
    const auto trigger=runtime.patrol_triggers.find(reference);if(trigger==runtime.patrol_triggers.end())return false;
    // TriggerSetBaseCharOnPatrolPath clears navP/LastNavP; patrol restarts at the destination.
    for(auto& w:runtime.walkers)if(w.tag==trigger->second.first){w.active=true;w.target=w.last=trigger->second.second;w.wait=0;
        w.link_tag=runtime.points.contains(w.target)?runtime.points.at(w.target).link_tag:std::string{};}
    return true;
}
// Incendio on a tentacula. Returns the burnt plant references (the VT1
// first forwards to its VT2s) with the reaction cue and first-hit events.
struct GroundsBurn {
    std::vector<std::int32_t> plants;
    std::vector<std::string> events;
    std::string sound;
    std::array<float,3> position{};
    bool wilt=false;  // VenomousTent2 HandleIncendioSpell: vt_small_wilt when it was not wilting yet
};
GroundsBurn BurnGroundsPlant(GroundsRuntime& runtime,const std::vector<CharacterDraw>& actors,std::int32_t reference){
    GroundsBurn result;
    const auto origin=[&](std::int32_t ref)->std::optional<std::array<float,3>>{
        const auto a=std::ranges::find(actors,ref,&CharacterDraw::actor_reference);
        if(a==actors.end()||!a->enabled)return std::nullopt;return AddVector(a->base_origin,a->cutscene_offset);};
    const auto hit=std::ranges::find(runtime.plants,reference,&GroundsPlant::actor);
    if(hit==runtime.plants.end()||!origin(reference))return result;
    const auto burn=[&](GroundsPlant& q){
        // Small: WiltTime more, capped at WiltTimeMax. Large: stun, or extend it to StunTimeMax.
        q.burnt=q.large?(q.burnt>0?std::min(q.burnt+q.stun_time,q.stun_max):q.stun_time):std::min(q.burnt+q.wilt_time,q.wilt_max);
        q.lunging=false;q.elapsed=0;q.hit_checked=false;
        if(!q.hit_once){q.hit_once=true;if(!q.event.empty())result.events.push_back(q.event);}
        result.plants.push_back(q.actor);
    };
    result.position=*origin(reference);
    result.wilt=!(hit->burnt>0);  // read before burn() extends the timer
    if(!hit->head)for(auto& q:runtime.plants){
        if(!q.head)continue;
        if(!hit->link.empty()){if(q.link!=hit->link)continue;}
        else{const auto at=origin(q.actor);if(!at)continue;const auto d=SubtractVector(*at,result.position);
            if(DotVector(d,d)>hit->affect_range*hit->affect_range)continue;}
        burn(q);
    }
    burn(*hit);
    const auto n=runtime.noise++;
    result.sound=hit->large?"vt_big_ouch"+std::to_string(1+n%3):n%2?"vt_small_ouch2":"vt_small_ouch1";
    return result;
}
bool IdleGroundsPlant(GroundsRuntime& runtime,std::int32_t reference){
    for(auto& p:runtime.plants)if(p.head&&p.actor==reference){p.idle=true;p.lunging=false;p.elapsed=0;return true;}
    return false;
}
bool StunGroundsSnail(GroundsRuntime& runtime,std::int32_t reference){
    for(auto& w:runtime.walkers)if(w.snail&&w.actor==reference){w.phase=1;w.elapsed=0;return true;}
    return false;
}
// kMapStandaloneSnails rows (Lev3_Troll's Endgame alcove): every
// placed Hog2.Snail runs the grounds snail controller (Snail.Timer slither cues,
// touch: 5 damage and stateStunned, HandleFlipSpell: stateStunned), with no
// other grounds content. Only standing snails are admitted (bFollowPatrolPoints
// off, no FirstPatrolPoint): such a snail never moves or lays slime, so the
// row needs no patrol points, trail texture or GROUNDS bank. The fields are
// read exactly as LoadGroundsMetadata reads them.
bool LoadStandaloneSnails(const wand::Hp1ActorVisualCensus& census,const std::vector<CharacterDraw>& cast,GroundsRuntime& output){
    if(census.status!=wand::Hp1ProfileStatus::ok)return false;
    GroundsRuntime result;
    for(const auto& a:census.actors){
        if(AsciiFold(a.qualified_class_name)!="hog2.snail")continue;
        const auto actor=std::ranges::find(cast,a.actor_reference,&CharacterDraw::actor_reference);
        if(actor==cast.end()){HPVR_LOGE("[hpvr.quest.snails] status=DRAW_MISSING actor=%d",a.actor_reference);return false;}
        GroundsWalker w;w.actor=a.actor_reference;w.tag=AsciiFold(a.tag);w.snail=true;
        if(const auto first=AsciiFold(SerializedName(a,"firstpatrolpointobjectname"));!first.empty()&&first!="none"){
            HPVR_LOGE("[hpvr.quest.snails] status=PATROL_SNAIL actor=%d",a.actor_reference);return false;}
        w.walk=GroundsClip(SerializedName(a,"walkanimname"));
        if(w.walk.empty()||!actor->clips.contains(w.walk))w.walk="breathe";
        w.speed=SerializedFloat(a,"groundspeed",0,110)*kMetersPerUnrealUnit;
        w.stun_time=SerializedFloat(a,"fstuntime",0,1.5F);
        w.trail_life=SerializedFloat(a,"fsnailtraillife",0,2);
        w.radius=a.collision_radius_serialized?a.collision_radius*kMetersPerUnrealUnit:.3F;
        w.height=a.collision_height_serialized?a.collision_height*kMetersPerUnrealUnit:.25F;
        for(const auto& p:a.serialized_properties)if(AsciiFold(p.name)=="bfollowpatrolpoints"&&p.boolean_value_serialized)w.active=p.boolean_value;
        if(w.active){HPVR_LOGE("[hpvr.quest.snails] status=PATROL_SNAIL actor=%d",a.actor_reference);return false;}
        w.initial_active=false;w.last_trail=actor->base_origin;w.sound_timer=3+float(a.actor_reference%501)*.01F;
        if(!std::isfinite(w.speed)||w.speed<=0||w.speed>10||w.stun_time<0||w.stun_time>120||w.trail_life<0||w.trail_life>30)return false;
        for(const auto* clip:{"idlefast","idle2stun","stun2idle"})if(!actor->clips.contains(clip)){
            HPVR_LOGE("[hpvr.quest.snails] status=CLIP_MISSING actor=%d clip=%s",a.actor_reference,clip);return false;}
        // stateStunned ends in loopanim('idleslow'), the class idle.
        const auto idle=GroundsClip(SerializedName(a,"idleanimname"));
        result.idle_clips.emplace(a.actor_reference,actor->clips.contains(idle)?idle:actor->clips.contains("idleslow")?"idleslow":"breathe");
        result.walkers.push_back(std::move(w));
    }
    HPVR_LOGI("[hpvr.quest.snails] status=READY snails=%zu",result.walkers.size());
    output=std::move(result);return true;
}
std::string SaveGrounds(const GroundsRuntime& s){
    // Version 3 adds each plant's Incendio state. A map nobody burnt keeps
    // writing the version-2 bank byte for byte.
    const bool burnt=std::ranges::any_of(s.plants,[](const auto& p){return p.burnt>0||p.hit_once||p.idle;});
    std::ostringstream out;out<<"GROUNDS "<<(burnt?3:2)<<' '<<std::setprecision(9)<<s.walkers.size();
    for(const auto& w:s.walkers){out<<' '<<w.actor<<' '<<w.active<<' '<<w.target<<' '<<w.last<<' '<<w.wait<<' '<<w.phase<<' '<<w.elapsed<<' '<<w.trail_timer<<' '<<w.sound_timer;
        for(float v:w.last_trail)out<<' '<<v;}
    out<<' '<<s.plants.size();
    for(const auto& p:s.plants){out<<' '<<p.actor<<' '<<p.elapsed<<' '<<p.clock<<' '<<p.timing<<' '<<p.lunging<<' '<<p.hit_checked;
        if(burnt)out<<' '<<p.burnt<<' '<<p.hit_once<<' '<<p.idle;}
    out<<' '<<s.trails.size();for(const auto& t:s.trails){for(float v:t.position)out<<' '<<v;out<<' '<<t.remaining;}
    out<<' '<<s.points.size();for(const auto& [ref,p]:s.points)out<<' '<<ref<<' '<<p.next;
    out<<' '<<s.speech_next.size();for(const auto& [ref,n]:s.speech_next)out<<' '<<ref<<' '<<n;
    return out.str();
}
bool RestoreGrounds(GroundsRuntime& s,const std::string& text){
    if(text.size()>16384)return false;
    auto next=s;std::istringstream in(text);std::string magic;unsigned version=0;std::size_t count=0;
    if(!(in>>magic>>version>>count)||magic!="GROUNDS"||version<1||version>3||count!=next.walkers.size())return false;
    const auto finite=[](float v){return std::isfinite(v)&&std::abs(v)<2000;};
    for(auto& w:next.walkers){std::int32_t ref=0;
        // Version 1 predates LastNavP; the target stands in for it.
        if(!(in>>ref>>w.active>>w.target)||(version>=2&&!(in>>w.last)))return false;
        if(version==1)w.last=w.target;
        if(!(in>>w.wait>>w.phase>>w.elapsed)||ref!=w.actor||(w.last&&!next.points.contains(w.last))||
            (w.target&&!next.points.contains(w.target))||(w.active&&!w.target)||!finite(w.wait)||w.wait<0||
            !finite(w.elapsed)||w.elapsed<0||w.phase>4||(!w.snail&&w.phase))return false;
        in>>w.trail_timer>>w.sound_timer;for(auto& v:w.last_trail)in>>v;
        if(!in||!finite(w.trail_timer)||w.trail_timer<0||w.trail_timer>.51F||!finite(w.sound_timer)||w.sound_timer<0||w.sound_timer>8||!std::ranges::all_of(w.last_trail,finite))return false;
    }
    if(!(in>>count)||count!=next.plants.size())return false;
    for(auto& p:next.plants){std::int32_t ref=0;
        if(!(in>>ref>>p.elapsed>>p.clock>>p.timing>>p.lunging>>p.hit_checked)||ref!=p.actor||p.timing>=6||
            !finite(p.elapsed)||p.elapsed<0||!finite(p.clock)||p.clock< -p.start_delay-.01F)return false;
        if(version>=3&&(!(in>>p.burnt>>p.hit_once>>p.idle)||!std::isfinite(p.burnt)||p.burnt<0||
            p.burnt>std::max(p.wilt_max,std::max(p.stun_max,p.stun_time))+.01F))return false;
    }
    if(!(in>>count)||count>256)return false;next.trails.clear();
    for(std::size_t i=0;i<count;++i){GroundsTrail t;for(auto& v:t.position)in>>v;in>>t.remaining;
        if(!in||!std::ranges::all_of(t.position,finite)||!finite(t.remaining)||t.remaining<=0||t.remaining>30)return false;
        next.trails.push_back(t);
    }
    if(!(in>>count)||count!=next.points.size())return false;
    for(auto& [ref,p]:next.points){int id=0,target=0;if(!(in>>id>>target)||id!=ref||(target&&!next.points.contains(target)))return false;
        bool allowed=target==p.next;
        for(const auto& [trigger,route]:next.reroutes)allowed=allowed||(route.first==ref&&route.second==target);
        if(!allowed)return false;p.next=target;
    }
    if(!(in>>count)||count>16)return false;next.speech_next.clear();
    for(std::size_t i=0;i<count;++i){int ref=0;unsigned n=0;if(!(in>>ref>>n)||ref<=0||n>1000000||!next.speech_next.emplace(ref,n).second)return false;}
    in>>std::ws;if(!in.eof())return false;s=std::move(next);return true;
}
// The triangles around each walking walker, gathered in one pass over the level. A walker's step tests only
// distances up to its own step and radius and a floor at most 3 m below, so its box holds every triangle that can
// change the answer; a full scan per ray cost 5 ms a frame on Lev2_fire1's 43000 triangles.
void GatherWalkerCollision(const GroundsRuntime& s,const std::vector<CharacterDraw>& actors,
    const std::vector<CollisionTriangle>& collision,float dt,std::vector<std::vector<CollisionTriangle>>& near){
    struct Box{std::size_t walker=0;std::array<float,3> low{},high{};};
    static thread_local std::vector<Box> boxes;boxes.clear();
    near.resize(s.walkers.size());for(auto& band:near)band.clear();
    for(std::size_t i=0;i<s.walkers.size();++i){
        const auto& w=s.walkers[i];if(!w.active||!w.target||w.wait>0||(w.snail&&w.phase))continue;
        const auto a=std::ranges::find(actors,w.actor,&CharacterDraw::actor_reference);if(a==actors.end()||!a->enabled)continue;
        const auto p=AddVector(a->base_origin,a->cutscene_offset);
        const float side=2*w.speed*dt+w.radius+.25F,up=std::max(.6F,std::max(.12F,w.height))+side;
        boxes.push_back({i,{p[0]-side,p[1]-3.0F,p[2]-side},{p[0]+side,p[1]+up,p[2]+side}});
    }
    if(boxes.empty())return;
    if(collision::GridOf(collision)){
        for(const auto& b:boxes)for(const auto& t:collision::Near(collision,b.low[0],b.high[0],b.low[2],b.high[2]))
            if(t.maximum[0]>=b.low[0]&&t.minimum[0]<=b.high[0]&&t.maximum[2]>=b.low[2]&&t.minimum[2]<=b.high[2]&&
               t.maximum[1]>=b.low[1]&&t.minimum[1]<=b.high[1])near[b.walker].push_back(t);
        return;
    }
    for(const auto& t:collision)for(const auto& b:boxes)
        if(t.maximum[0]>=b.low[0]&&t.minimum[0]<=b.high[0]&&t.maximum[2]>=b.low[2]&&t.minimum[2]<=b.high[2]&&
           t.maximum[1]>=b.low[1]&&t.minimum[1]<=b.high[1])near[b.walker].push_back(t);
}
unsigned AdvanceGrounds(GroundsRuntime& s,std::vector<CharacterDraw>& actors,MapEventGraph& graph,
    const std::vector<CollisionTriangle>& collision,const std::array<float,3>& body,float seconds,bool controlled,std::int32_t speaker){
    s.sounds.clear();s.sound_actors.clear();s.hurt_sound.clear();  // sound_actors
    if(!std::isfinite(seconds)||seconds<=0||controlled)return 0;
    const float dt=std::min(seconds,.05F);unsigned damage=0;
    const auto actor_for=[&](int ref)->CharacterDraw*{const auto a=std::ranges::find(actors,ref,&CharacterDraw::actor_reference);return a==actors.end()?nullptr:&*a;};
    const auto touch=[&](const std::array<float,3>& p,float radius,float height){
        const auto d=SubtractVector(body,p);return std::hypot(d[0],d[2])<radius+kPlayerCapsuleRadiusMeters&&std::abs(d[1])<height+kPlayerCapsuleHalfHeightMeters;};
    const auto clear=[&](const auto& a,const auto& b){const auto d=SubtractVector(b,a);const float len=std::sqrt(DotVector(d,d));return len<.001F||BasicRayDistance(collision,a,ScaleVector(d,1/len))>=len-.03F;};
    // SnailTrailColObj: the slime itself makes the hit sound (snail_hit_01/02).
    for(auto& t:s.trails){t.remaining-=dt;if(t.remaining>0&&touch(t.position,10*kMetersPerUnrealUnit,.1F)){damage=std::max(damage,5U);
        if(s.hurt_sound.empty())s.hurt_sound=s.noise%2?"snail_hit_02":"snail_hit_01";}}
    std::erase_if(s.trails,[](const auto& t){return t.remaining<=0;});
    static thread_local std::vector<std::vector<CollisionTriangle>> near;
    GatherWalkerCollision(s,actors,collision,dt,near);
    for(auto& w:s.walkers){
        const auto& around=near[static_cast<std::size_t>(&w-s.walkers.data())];
        auto* a=actor_for(w.actor);if(!a||!a->enabled||speaker==w.actor)continue;
        auto position=AddVector(a->base_origin,a->cutscene_offset);
        const auto pose=[&](const char* clip,float time,bool loop){a->active_clip=clip;a->animation_time=time;a->animation_loop=loop;};
        if(w.snail){w.sound_timer-=dt;if(w.sound_timer<=0){s.sounds.emplace_back(w.actor%2?"snail_slither1":"snail_slither2",position);s.sound_actors.push_back(w.actor);w.sound_timer=3+float(w.actor%501)*.01F;}}
        if(w.snail&&w.phase){
            w.elapsed+=dt;
            if(w.phase==1){pose("idlefast",w.elapsed,true);a->yaw=a->desired_yaw+std::min(1.F,w.elapsed/.6F)*kTau;
                if(w.elapsed>=.6F){w.phase=2;w.elapsed=0;a->yaw=a->desired_yaw;}}
            else if(w.phase==2){pose("idle2stun",w.elapsed,false);if(w.elapsed>=a->clips.at("idle2stun").duration){w.phase=3;w.elapsed=0;}}
            else if(w.phase==3){pose("idle2stun",a->clips.at("idle2stun").duration,false);if(w.elapsed>=w.stun_time){w.phase=4;w.elapsed=0;}}
            else {pose("stun2idle",w.elapsed,false);if(w.elapsed>=a->clips.at("stun2idle").duration){w.phase=0;w.elapsed=0;
                // stateStunned ends in LoopAnim('idleslow'), so a snail paused at a point is not left on the last stun frame.
                if(w.wait>0&&a->clips.contains("idleslow"))pose("idleslow",0,true);}}
            continue;
        }
        if(w.snail&&touch(AddVector(position,{0,w.height,0}),w.radius,w.height)&&clear(AddVector(position,{0,w.height,0}),body)){
            s.sounds.emplace_back(GroundsStunSound(s),position);s.sound_actors.push_back(w.actor);damage=std::max(damage,5U);w.phase=1;w.elapsed=0;
            // bGoBackToLastNavPoint: navP=LastNavP (LastNavP itself is unchanged, as in
            // baseChar moveLoop) and the stateGotoPatrol/stateStunned detour drops any PatrolPoint pause.
            // Flipendo (StunGroundsSnail, HandleFlipSpell) does not set the flag.
            if(s.touch_reverses&&w.active&&w.last){w.target=w.last;w.wait=0;}
            continue;
        }
        if(!w.active||!w.target)continue;
        if(w.wait>0){w.wait=std::max(0.F,w.wait-dt);continue;}
        const auto& point=s.points.at(w.target);auto delta=SubtractVector(point.position,position);delta[1]=0;
        const float distance=std::hypot(delta[0],delta[2]);
        if(distance<.035F){
            if(!point.event.empty())graph.Dispatch(point.event);
            const auto current=w.target;
            w.target=point.next?point.next:ClosestGroundsPatrolPoint(s,position,w.last,current,w.link_tag);
            w.last=current;w.active=w.target!=0;w.wait=point.wait;w.leg=-1;
            if(w.fray&&w.wait<=0)continue;  // no pause: the walk loop goes on
            // statePatrolPointPause loops PauseAnim and turns to lookdir.
            a->active_clip=w.wait>0&&a->clips.contains(point.animation)?point.animation:"breathe";
            a->animation_time=0;a->animation_loop=true;
            if(w.wait>0&&point.use_look){a->desired_yaw=point.look_yaw;if(s.slide_blocked)a->yaw=point.look_yaw;} // HF3 snaps
            continue;
        }
        auto move=ScaleVector(delta,std::min(distance,w.speed*dt)/distance);
        // The leg from PrevPatrolPoint; the approach to the first point stays straight.
        if(w.fray&&point.previous&&w.last==point.previous&&point.tangent.valid){
            const auto& from=s.points.at(point.previous);
            if(from.tangent.valid){
                const auto step=patrol_spline::Step(position,from.position,from.tangent,point.position,point.tangent,w.speed,dt,w.leg);
                if(std::hypot(step[0],step[2])>1e-5F){move=step;const float length=std::hypot(step[0],step[2]);delta=ScaleVector(step,distance/length);}
            }
        }
        const auto raised=AddVector(position,{0,std::max(.12F,w.height),0});
        if(BasicRayDistance(around,raised,ScaleVector(delta,1/distance))<std::min(distance,w.speed*dt)+w.radius+.002F){
            // Retail MoveToward slides along a blocker instead of freezing: the
            // last few centimetres to a point beside a wall step straight in, and a blocked leg
            // steers up to 70 degrees off the direct line (HF3 prefect: BlockAll37 by PP4, wall by PP7).
            if(!s.slide_blocked){a->active_clip="breathe";continue;} // rows without slide_blocked freeze in place
            bool slid=false;
            if(distance<=w.radius)slid=BasicRayDistance(around,raised,ScaleVector(delta,1/distance))>=distance-.002F;
            for(const float turn:{.6F,-.6F,1.2F,-1.2F}){
                if(slid)break;
                const float c=std::cos(turn),sn=std::sin(turn);
                const std::array<float,3> dir{(delta[0]*c-delta[2]*sn)/distance,0,(delta[0]*sn+delta[2]*c)/distance};
                const float step=std::min(distance,w.speed*dt);
                // Never closer than the walker radius to whatever blocked the direct line.
                if(BasicRayDistance(around,raised,dir)>=step+w.radius+.002F&&
                   BasicRayDistance(around,AddVector(raised,ScaleVector(dir,step)),ScaleVector(delta,1/distance))>=w.radius+.002F){
                    move=ScaleVector(dir,step);slid=true;}
            }
            if(!slid){a->active_clip="breathe";continue;}
        }
        auto target=AddVector(position,move);float floor=0;
        if(!FindPropGroundBelow(around,AddVector(target,{0,.3F,0}),&floor)||std::abs(floor-position[1])>.35F)continue;
        target[1]=floor;a->cutscene_offset=SubtractVector(target,a->base_origin);
        a->yaw=a->desired_yaw=std::atan2(move[0],move[2]);a->active_clip=w.walk;a->animation_loop=true;
        if(w.snail){w.trail_timer+=dt;if(w.trail_timer>=.5F){w.trail_timer=0;
            const auto gap=SubtractVector(target,w.last_trail);
            if(DotVector(gap,gap)>std::pow(20*kMetersPerUnrealUnit,2)&&s.trails.size()<256){
                w.last_trail=target;s.trails.push_back({AddVector(target,{0,.015F,0}),w.trail_life*.9F});
            }
        }}
    }
    for(auto& p:s.plants){
        auto* a=actor_for(p.actor);if(!a||!a->enabled)continue;
        auto position=AddVector(a->base_origin,a->cutscene_offset);
        if(p.burnt>0){
            // Wilted or stunned: no lunge and no damage (the small VT1 also
            // drops its collision). VT2 heads hold their stun pose.
            p.burnt=std::max(0.0F,p.burnt-dt);
            const char* clip=p.head&&a->clips.contains("stunned")?"stunned":"breathe";
            if(p.burnt>0){a->active_clip=clip;a->animation_loop=true;}
            else{a->active_clip="breathe";a->animation_time=0;a->animation_loop=true;}
            continue;
        }
        if(!p.head){if(touch(AddVector(position,{0,.3F,0}),p.radius,.3F)&&clear(AddVector(position,{0,.3F,0}),body))damage=std::max(damage,5U);continue;}
        const auto direction=SubtractVector(body,position);
        const float relative=std::remainder(std::atan2(direction[0],direction[2])-p.authored_yaw,kTau);
        a->yaw=a->desired_yaw=p.authored_yaw+std::clamp(relative,-p.turn_limit,p.turn_limit);
        const std::array<float,3> forward{std::sin(a->yaw),0,std::cos(a->yaw)};
        const auto hit=[&](float length,float height,float radius){const auto mouth=AddVector(AddVector(position,ScaleVector(forward,length)),{0,height,0});
            const auto d=SubtractVector(body,mouth);return DotVector(d,d)<radius*radius&&clear(AddVector(position,{0,height,0}),mouth)&&clear(mouth,body);};
        if(hit(p.radius+(p.idle_radius+p.idle_distance)*p.scale,.2F*p.scale,p.idle_radius*p.scale))damage=std::max(damage,p.damage);
        p.clock+=dt;
        if(p.idle&&!p.lunging)continue;
        if(!p.lunging&&p.clock>p.timings[p.timing][0]){p.clock-=p.timings[p.timing][0];p.lunging=true;p.elapsed=0;p.hit_checked=false;s.sounds.emplace_back("vt_small_attack"+std::to_string(1+(p.actor+p.timing)%5),position);s.sound_actors.push_back(p.actor);}
        if(p.lunging){
            const float speed=p.timings[p.timing][1]>0?p.timings[p.timing][1]:1;
            p.elapsed+=dt;a->active_clip="attack";a->animation_time=p.elapsed*speed;a->animation_loop=false;
            if(!p.hit_checked&&p.elapsed*speed>=p.extend){p.hit_checked=true;
                if(hit(p.mouth_distance*p.scale,.25F*p.scale,p.mouth_radius*p.scale)||
                   hit(p.mouth_distance*p.scale*.6F,.15F*p.scale,p.mouth_radius*p.scale))damage=std::max(damage,p.damage);}
            if(p.elapsed*speed>=p.attack_time){p.lunging=false;p.elapsed=0;p.timing=(p.timing+1)%6;
                if(p.timing&&p.timings[p.timing][1]==0)p.timing=0;a->active_clip="breathe";a->animation_time=0;a->animation_loop=true;}
        }
    }
    return damage;
}
// One tick of the standalone snails: AdvanceGrounds, then a
// snail whose stun has ended loops its idle again (a standing snail has no
// walk leg that would reset the clip). Returns the contact damage.
unsigned AdvanceStandaloneSnails(GroundsRuntime& s,std::vector<CharacterDraw>& actors,MapEventGraph& graph,
    const std::vector<CollisionTriangle>& collision,const std::array<float,3>& body,float seconds,bool controlled,std::int32_t speaker){
    std::vector<unsigned> before;for(const auto& w:s.walkers)before.push_back(w.phase);
    const auto damage=AdvanceGrounds(s,actors,graph,collision,body,seconds,controlled,speaker);
    for(std::size_t i=0;i<s.walkers.size();++i){
        const auto& w=s.walkers[i];if(w.phase||!before[i])continue;
        const auto a=std::ranges::find(actors,w.actor,&CharacterDraw::actor_reference);
        const auto idle=s.idle_clips.find(w.actor);
        if(a!=actors.end()&&idle!=s.idle_clips.end()&&a->clips.contains(idle->second)){
            a->active_clip=idle->second;a->animation_time=0;a->animation_loop=true;}
    }
    return damage;
}
// A checkpoint restarts standalone snails from the authored
// placement: idle loop, yaw from the checkpoint's draw state.
void ResetStandaloneSnailPoses(const GroundsRuntime& s,std::vector<CharacterDraw>& actors){
    for(const auto& w:s.walkers){
        const auto a=std::ranges::find(actors,w.actor,&CharacterDraw::actor_reference);
        const auto idle=s.idle_clips.find(w.actor);
        if(a!=actors.end()&&idle!=s.idle_clips.end()&&a->clips.contains(idle->second)){
            a->active_clip=idle->second;a->animation_time=0;a->animation_loop=true;}
    }
}
// The first non-camera, non-Harry track with a speech command speaks first.
std::int32_t FirstCutsceneSpeaker(const IntroCutscene& scene,std::int32_t harry){
    for(const auto& track:scene.tracks){
        if(track.camera||track.actor_reference==harry||!track.actor_reference)continue;
        for(const auto& line:track.commands){
            const auto folded=AsciiFold(line);const auto op=folded.substr(0,folded.find(' '));
            if(dialogue::SpeechCommand(op))return track.actor_reference;
        }
    }
    return 0;
}
void BindGroundsSpeakers(GroundsRuntime& grounds,const ChallengeRuntime& challenge,std::int32_t harry){
    grounds.scene_speakers.clear();
    for(const auto& [ref,scene]:challenge.scenes)if(const auto speaker=FirstCutsceneSpeaker(scene,harry))
        grounds.scene_speakers.emplace(AsciiFold(scene.object_name),speaker);
}
// The opening walk's destination: the first moveto at or after Harry's next
// command, provided only capture/sleep/moveto (or blank) commands come first.
// On Lev2_HogFront this is cutmark27, then cutmark28, then nothing.
const CutsceneLocation* OpeningWalkTarget(const IntroCutscene& scene,const CutsceneTrack& track){
    const std::size_t first=track.next_command;
    for(std::size_t i=0;i<track.commands.size();++i){
        const auto line=AsciiFold(track.commands[i]);const auto op=line.substr(0,line.find(' '));
        if(op=="moveto"&&i>=first){
            auto alias=line.substr(line.find(' ')+1);
            while(!alias.empty()&&(alias.back()==' '||alias.back()=='\t'))alias.pop_back();
            for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)==alias)return &loc;
            return nullptr;
        }
        if(!op.empty()&&op!="capture"&&op!="sleep"&&op!="moveto")return nullptr;
    }
    return nullptr;
}
// Lev2_HogFront's retail opening walks Harry from harry0 at the castle door
// out to cutmark27 and cutmark28. Our player already stands at PlayerStart beside
// cutmark28, so replaying that walk backs Harry into the door and the first-person
// view faces it for the first second. In first person the walk is skipped and Harry
// faces Hagrid, the scene's first speaker, from frame one.
bool SkipsFirstPersonOpeningWalk(unsigned map_id,const GroundsRuntime& grounds,const IntroCutscene& scene){
    return map_id==kHogwartsGroundsMapId&&!grounds.opening_scene_name.empty()&&
           AsciiFold(scene.object_name)==grounds.opening_scene_name;
}
// A moveto of the opening walk: only capture/sleep/moveto (or blank) lines up to it.
bool IsOpeningWalkCommand(const CutsceneTrack& track,std::size_t index){
    if(index>=track.commands.size())return false;
    for(std::size_t i=0;i<=index;++i){
        const auto line=AsciiFold(track.commands[i]);const auto op=line.substr(0,line.find(' '));
        if(!op.empty()&&op!="capture"&&op!="sleep"&&op!="moveto")return false;
    }
    const auto line=AsciiFold(track.commands[index]);
    return line.substr(0,line.find(' '))=="moveto";
}
void FaceGroundsCinematicTarget(const IntroCutscene& scene,std::vector<CharacterDraw>& actors,const GroundsRuntime& grounds,std::int32_t harry,
                                unsigned map_id=0){
    if(scene.harry_released)return;
    auto focus=CinematicTarget(scene,actors);
    const auto name=AsciiFold(scene.object_name);
    const auto authored=grounds.scene_speakers.find(name);
    std::int32_t speaker=authored==grounds.scene_speakers.end()?0:authored->second;
    for(const auto& track:scene.tracks)if(track.dialogue_waiting&&track.actor_reference!=harry&&!track.camera)speaker=track.actor_reference;
    for(const auto& actor:actors)if(actor.actor_reference==speaker)focus=AddVector(actor.base_origin,actor.cutscene_offset);
    // Before the opening walk starts, face the first destination on frame one.
    if(!SkipsFirstPersonOpeningWalk(map_id,grounds,scene)&&
       !grounds.opening_scene_name.empty()&&name==grounds.opening_scene_name)for(const auto& track:scene.tracks)
        if(track.actor_reference==harry)if(const auto* loc=OpeningWalkTarget(scene,track))focus=loc->position;
    for(auto& actor:actors)if(actor.player&&focus){
        const auto d=SubtractVector(*focus,AddVector(actor.base_origin,actor.cutscene_offset));
        if(std::hypot(d[0],d[2])>.05F)actor.yaw=actor.desired_yaw=std::atan2(d[0],d[2]);
    }
}

void BindGroundsScripts(ChallengeRuntime& challenge,const wand::Hp1ActorVisualCensus& census){
    for(auto& [ref,scene]:challenge.scenes)for(auto& track:scene.tracks){
        for(auto& line:track.commands){
            if(line.starts_with("("))line="emote "+line;
            if(AsciiFold(line)=="animate breath")line="animate breathe";
            // HF2 CutScene5 has Ron `Animate Talk`; his mesh names it talk2.
            if(dialogue::CueKey(line)=="animate talk")line="animate talk2";
            if(AsciiFold(line).starts_with("none "))line="rem "+line;
        }
        for(const auto& actor:census.actors)if(actor.actor_reference==track.actor_reference){
            track.walk_clip=GroundsClip(SerializedName(actor,"cutwalkanim"));
            track.talk_clip=GroundsClip(SerializedName(actor,"cuttalkanim"));
            const auto idle=GroundsClip(SerializedName(actor,"cutidleanim"));if(!idle.empty())track.idle_clip=idle;
        }
    }
}

float GroundsCrossingDelay(const IntroCutscene& scene,const CutsceneTrack& track,const std::vector<DoorDraw>& doors){
    if(track.actor_reference!=751&&track.actor_reference!=762)return 0;
    if(scene.object_name!="cutscene8"&&scene.object_name!="cutscene3")return 0;
    float wait=0;const int platform=scene.object_name=="cutscene8"?2185:3224;
    for(const auto& door:doors)if((door.actor_reference==platform||door.tag=="ssd")&&door.opening){
        // A door still in its DelayTime has its whole travel ahead of it.
        if(door.delay_pending>0)wait=std::max(wait,door.delay_pending+door.open_seconds*float(door.motion.count-1-door.motion.current)+.05F);
        else if(door.motion.moving)wait=std::max(wait,door.motion.seconds*(1-door.motion.phase+float(door.motion.count-1-door.motion.target))+.05F);
    }
    return wait;
}

unsigned TransportGroundsRiders(const DoorDraw& door,const movers::Key& old_pose,const std::vector<CollisionTriangle>& base,
    std::vector<CharacterDraw>& actors,IntroCutscene& scene){
    if(door.actor_reference!=2185&&door.actor_reference!=3224)return 0;
    const auto before=movers::BuildTransform(door.placement,old_pose),after=movers::BuildTransform(door.placement,door.motion.pose);
    unsigned riders=0;
    for(auto& actor:actors)if(actor.enabled&&!actor.player&&!actor.flying){
        if(std::ranges::any_of(scene.tracks,[&](const auto& t){return t.actor_reference==actor.actor_reference&&t.moving;}))continue;
        const auto feet=AddVector(actor.base_origin,actor.cutscene_offset);bool supported=false;
        for(auto triangle:base){
            for(auto& p:triangle.vertices)p=movers::TransformPoint(before,p);
            if(!NormalizeVector(CrossVector(SubtractVector(triangle.vertices[1],triangle.vertices[0]),SubtractVector(triangle.vertices[2],triangle.vertices[0])),&triangle.normal))continue;
            float height=0;if(CollisionTriangleSupportHeightAtXZ(triangle,feet[0],feet[2],&height)&&std::abs(height-feet[1])<.08F){supported=true;break;}
        }
        if(!supported)continue;
        const auto original=movers::InverseApply(before.basis,SubtractVector(feet,before.translation));
        const auto delta=SubtractVector(movers::TransformPoint(after,original),feet);
        actor.cutscene_offset=AddVector(actor.cutscene_offset,delta);
        for(auto& track:scene.tracks)if(track.actor_reference==actor.actor_reference)track.position=AddVector(track.position,delta);
        ++riders;
    }
    return riders;
}
