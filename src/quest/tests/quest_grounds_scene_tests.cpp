#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
CollisionTriangle Tri(std::array<float,3> a,std::array<float,3> b,std::array<float,3> c){
    CollisionTriangle t;t.vertices={a,b,c};t.minimum=t.maximum=a;
    for(auto p:t.vertices)for(unsigned i=0;i<3;++i){t.minimum[i]=std::min(t.minimum[i],p[i]);t.maximum[i]=std::max(t.maximum[i],p[i]);}
    NormalizeVector(CrossVector(SubtractVector(b,a),SubtractVector(c,a)),&t.normal);return t;
}
GroundsRuntime Fixture(){
    GroundsRuntime s;GroundsWalker w;w.actor=10;w.target=w.first=1;w.tag="snail";w.snail=w.active=w.initial_active=true;w.speed=1;w.stun_time=.2F;
    s.walkers.push_back(w);s.points[1]={1,2,{0,0,4},.1F,"",""};s.points[2]={2,1,{0,0,0},0,"",""};
    s.points[3]={3,0,{1,0,4},0,"",""};s.reroutes[40]={1,3};s.patrol_triggers[50]={"snail",2};return s;
}
hpvr::wand::Hp1ClassDefaultProperty TextProperty(std::string name,std::string value){
    hpvr::wand::Hp1ClassDefaultProperty p;p.name=std::move(name);p.text_value=std::move(value);p.text_value_serialized=true;return p;
}
hpvr::wand::Hp1ActorVisual CensusActor(std::int32_t ref,std::string cls,std::string tag,std::string attach={}){
    hpvr::wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);a.object_name="Object"+std::to_string(ref);a.tag=std::move(tag);
    if(!attach.empty())a.serialized_properties.push_back(TextProperty("AttachTag",attach));
    return a;
}
std::int32_t Named(const hpvr::wand::Hp1ActorVisualCensus& census,std::string_view name){
    for(const auto& a:census.actors)if(AsciiFold(a.object_name)==AsciiFold(name))return a.actor_reference;
    throw std::runtime_error("owned actor missing: "+std::string(name));
}
void OwnedGrounds(const std::filesystem::path& root,unsigned& checks){
    auto check=[&](bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);};
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/"Maps/Lev2_HogFront.unr");
    check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned grounds census loads");
    const auto attached=LoadMoverAttachments(census);
    const auto parent=[&](const char* child){const auto i=attached.find(Named(census,child));return i==attached.end()?0:i->second;};
    check(parent("DragonStatue4")==Named(census,"Mover42")&&parent("DragonStatue5")==Named(census,"Mover43")&&
        parent("DragonStatue3")==Named(census,"Mover49")&&parent("DragonStatue6")==Named(census,"Mover50")&&
        parent("DragonStatue1")==Named(census,"Mover36"),"owned dragon statues ride their pedestal movers");
    check(parent("DragonStatue7")==Named(census,"Mover28")&&parent("DragonStatue0")==Named(census,"Mover28"),
        "owned Mover28 carries both DragonStatueAA statues, as retail SetBase does");
    check(parent("ParticleFX0")==Named(census,"Mover14"),"owned Fountainwater keeps the last PostBeginPlay parent (Mover14)");
    std::cout<<"OWNED_GROUNDS_ATTACHMENTS="<<attached.size()<<'\n';
    // PatrolPoint23 names Tag PatrolPoint25, which no point carries: baseChar
    // falls back to the closest point, excluding the last and current ones.
    GroundsRuntime patrol;
    for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name)=="engine.patrolpoint"){
        check(AsciiFold(a.tag)!="patrolpoint25","owned PatrolPoint25 tag is unused");
        patrol.points[a.actor_reference]={a.actor_reference,0,{a.location_unreal.x,a.location_unreal.y,a.location_unreal.z},0,"",""};
    }
    const auto at=patrol.points.at(Named(census,"PatrolPoint23")).position;
    check(ClosestGroundsPatrolPoint(patrol,at,Named(census,"PatrolPoint22"),Named(census,"PatrolPoint23"),"")==Named(census,"PatrolPoint25"),
        "owned Hagrid lap continues from PatrolPoint23 to PatrolPoint25");
    const auto sounds=AuthoredMapSoundNames(census);
    const auto has=[&](const char* name){return std::ranges::any_of(sounds,[&](const auto& n){return AsciiFold(n)==AsciiFold(name);});};
    check(has("spawn_flash")&&has("bushes_rustle")&&has("Earth_Door_01")&&has("stone_door_long")&&sounds.size()>=19,"owned mover and special-event sounds found");
    std::cout<<"OWNED_GROUNDS_AUTHORED_SOUNDS="<<sounds.size()<<'\n';
    std::vector<DoorDraw> doors(3);for(unsigned i=0;i<3;++i)doors[i].actor_reference=Named(census,("Mover"+std::to_string(55+i)).c_str());
    BindMoverAuthoring(doors,census);
    check(std::abs(doors[0].delay-.5F)<.001F&&std::abs(doors[1].delay-1.5F)<.001F&&std::abs(doors[2].delay-2.5F)<.001F&&
        AsciiFold(doors[0].sounds[static_cast<unsigned>(MoverCue::opening)]).starts_with("earth_door"),"owned SSD earth doors stagger by DelayTime");
    FrontAssets assets;check(LoadFrontAssets(root,&assets,kHogwartsGroundsMapId),"owned grounds frontend loads");
    check(GameplayDialogueIndex(assets,"spawn_flash")&&GameplayDialogueIndex(assets,"bushes_rustle")&&GameplayDialogueIndex(assets,"snail_hit_02"),
        "owned grounds audio plan carries spawn_flash and bushes_rustle");
    {   // Several positional ambient loops instead of one global loop.
        const auto map=root/"Maps/Lev2_HogFront.unr";hpvr_hp1_player_start_report start{};
        check(hpvr_hp1_load_player_start_utf8(map.string().c_str(),kMetersPerUnrealUnit,0,&start)==HPVR_HP1_PROFILE_OK,"owned grounds player start");
        WorldMetadata world;check(LoadWorldMetadata(root,map,start,start.rotation_units[1]*kTau/65536.0F,&world),"owned grounds world metadata");
        std::size_t loops_with_emitters=0;
        for(std::size_t loop=0;loop<=world.ambient_loops.size();++loop)
            if(std::ranges::any_of(world.ambient_loop_emitters,[&](const auto& e){return e.loop==loop;}))++loops_with_emitters;
        std::cout<<"OWNED_GROUNDS_AMBIENT primary="<<world.ambient_object<<" extra_loops="<<world.ambient_loops.size();
        std::vector<std::string> names;
        for(std::size_t i=0;i<world.ambient_loops.size();++i)names.push_back(AsciiFold(world.ambient_loops[i].status==hpvr::wand::Hp1ProfileStatus::ok?
            world.ambient_loops[i].object_name:world.ambient_mpeg_loops.at(i).object_name));
        for(const auto& n:names)std::cout<<' '<<n;
        std::cout<<" emitters="<<world.ambient_loop_emitters.size()<<'\n';
        check(std::ranges::count(names,"amb_outside1")==1&&std::ranges::count(names,"amb_fountain")==1&&
            world.ambient_loop_emitters.size()==11&&loops_with_emitters==2,"owned grounds mixes AMB_outside1 and all ten fountain emitters by distance");
        check(std::ranges::none_of(world.ambient_loop_emitters,[](const auto& e){return e.loop==0;}),"owned grounds no longer plays the generic fallback loop");
        // The loaders give the known values on map 5.
        const float yaw=start.rotation_units[1]*kTau/65536.0F;
        const auto& counts=FindQuestMap(kHogwartsGroundsMapId)->counts;
        ChallengeRuntime challenge;
        check(LoadChallengeMetadata(census,start,yaw,challenge,counts.challenge_scenes,true,true)&&challenge.scenes.size()==6,
            "owned grounds challenge scenes come from the campaign row");
        ChallengeRuntime any_count;check(LoadChallengeMetadata(census,start,yaw,any_count,0,true,true),"a zero scene count accepts the census");
        check(campaign::CensusHarryActor(census)==277&&QuestHarryActor(kHogwartsGroundsMapId)==277,"census Harry matches the former literal 277");
        BindGroundsScripts(challenge,census);
        GroundsRuntime speakers;BindGroundsSpeakers(speakers,challenge,277);
        const auto speaker=[&](const char* scene){const auto i=speakers.scene_speakers.find(scene);return i==speakers.scene_speakers.end()?0:i->second;};
        std::cout<<"OWNED_GROUNDS_SPEAKERS cutscene0="<<speaker("cutscene0")<<" cutscene4="<<speaker("cutscene4")
            <<" cutscene8="<<speaker("cutscene8")<<" cutscene3="<<speaker("cutscene3")<<'\n';
        check(speaker("cutscene0")==1223&&speaker("cutscene4")==752&&speaker("cutscene8")==751&&speaker("cutscene3")==751,
            "authored first speakers equal the former 1223/752/751 literals");
        unsigned snails=0,plants=0;std::string opening;
        for(const auto& a:census.actors){const auto cls=AsciiFold(a.qualified_class_name);
            snails+=cls=="hog2.snail";plants+=cls=="hog2.venomoustent1"||cls=="hog2.venomoustent2";
            if(cls=="hpbase.cutscene")for(const auto& p:a.serialized_properties)
                if(AsciiFold(p.name)=="blevelloadstarts"&&p.boolean_value_serialized&&p.boolean_value)opening=AsciiFold(a.object_name);}
        check(snails==counts.grounds_snails&&plants==counts.grounds_plants&&opening=="cutscene0","census counts equal the map-5 row (6 snails, 28 tentacula)");
        for(const auto& [ref,scene]:challenge.scenes)if(scene.object_name=="cutscene0")for(auto track:scene.tracks)if(track.actor_reference==277){
            for(unsigned next=0;next<8;++next){track.next_command=next;const auto* loc=OpeningWalkTarget(scene,track);
                const char* expected=next<4?"cutmark27":next==4?"cutmark28":nullptr;
                check(expected?loc&&AsciiFold(loc->alias)==expected:loc==nullptr,"owned opening walk faces cutmark27 then cutmark28, as before");}
            std::cout<<"OWNED_GROUNDS_OPENING_WALK=PASS\n";
        }
    }
    // Map 3 also attaches plain-Mover children; its AttachMover parents must not change.
    const auto charms=hpvr::wand::inspect_hp1_actor_visuals(root/"Maps/Lev_Tut3.unr");
    check(charms.status==hpvr::wand::Hp1ProfileStatus::ok,"owned charms census loads");
    const auto now=LoadMoverAttachments(charms);std::size_t plain=0;
    for(const auto& a:charms.actors)if(AsciiFold(a.qualified_class_name)=="engine.attachmover"){
        std::string tag;for(const auto& p:a.serialized_properties)if(AsciiFold(p.name)=="attachtag"&&p.text_value_serialized)tag=AsciiFold(p.text_value);
        if(tag.empty())continue;
        for(const auto& child:charms.actors)if(AsciiFold(child.tag)==tag&&!AsciiFold(child.qualified_class_name).ends_with("mover")){
            const auto found=now.find(child.actor_reference);
            check(found!=now.end()&&found->second==a.actor_reference,"owned charms AttachMover parents unchanged");
        }
    }
    for(const auto& [child,mover]:now){(void)child;for(const auto& a:charms.actors)if(a.actor_reference==mover&&AsciiFold(a.qualified_class_name)!="engine.attachmover")++plain;}
    std::cout<<"OWNED_CHARMS_ATTACHMENTS="<<now.size()<<" plain_mover="<<plain<<'\n';
}
std::vector<CharacterDraw> Cast(){
    CharacterDraw a;a.actor_reference=10;a.enabled=true;
    for(const auto* name:{"breathe","idlefast","idle2stun","stun2idle"})a.clips[name].duration=.1F;
    return {a};
}
}
int main(int argc,char** argv){try{
    unsigned checks=0;auto check=[&](bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);};
    const std::vector<CollisionTriangle> floor{Tri({-10,0,-10},{10,0,10},{10,0,-10}),Tri({-10,0,-10},{-10,0,10},{10,0,10})};
    for(float hz:{72.F,90.F,120.F}){
        auto s=Fixture();auto actors=Cast();MapEventGraph graph;float dt=1/hz;
        for(unsigned frame=0;frame<unsigned(hz);++frame)(void)AdvanceGrounds(s,actors,graph,floor,{8,2,8},dt,false,0);
        check(std::abs(actors[0].cutscene_offset[2]-1)<.002F,"patrol speed independent of refresh rate");
        check(!s.trails.empty(),"moving snail leaves visible hazard records");
        const auto bank=SaveGrounds(s);auto restored=Fixture();check(RestoreGrounds(restored,bank)&&SaveGrounds(restored)==bank,"moving checkpoint round trip");
        check(StunGroundsSnail(s,10)&&!StunGroundsSnail(s,11),"spell only stuns a known snail");
        const auto position=actors[0].cutscene_offset;
        for(unsigned frame=0;frame<unsigned(hz*.7F);++frame)(void)AdvanceGrounds(s,actors,graph,floor,{8,2,8},dt,false,0);
        check(actors[0].cutscene_offset==position&&s.walkers[0].phase!=0,"stun holds the patrol during its animation");
        auto held=Fixture();check(RestoreGrounds(held,SaveGrounds(s))&&held.walkers[0].phase==s.walkers[0].phase,"mid-stun save retains phase");
        for(unsigned frame=0;frame<unsigned(hz*2);++frame)(void)AdvanceGrounds(s,actors,graph,floor,{8,2,8},dt,false,0);
        check(s.walkers[0].phase==0&&actors[0].cutscene_offset[2]>position[2]+1,"stun ends and patrol resumes");
        const auto paused=SaveGrounds(s);const auto old=actors[0].cutscene_offset;
        check(AdvanceGrounds(s,actors,graph,floor,{0,0,0},dt,true,0)==0&&SaveGrounds(s)==paused&&actors[0].cutscene_offset==old,"cinematic freezes attacks and patrols");
        (void)AdvanceGrounds(s,actors,graph,floor,{8,2,8},dt,false,10);
        check(actors[0].cutscene_offset==old,"speaking actor does not walk away mid-line");
        auto walls=floor;walls.push_back(Tri({-5,0,1.5F},{5,0,1.5F},{5,5,1.5F}));walls.push_back(Tri({-5,0,1.5F},{5,5,1.5F},{-5,5,1.5F}));
        s=Fixture();actors=Cast();for(unsigned frame=0;frame<unsigned(hz*3);++frame)(void)AdvanceGrounds(s,actors,graph,walls,{8,2,8},dt,false,0);
        check(actors[0].cutscene_offset[2]<1.5F-s.walkers[0].radius+.02F,"patrol cannot cross closed wall");
        s=Fixture();actors=Cast();check(AdvanceGrounds(s,actors,graph,floor,{0,.3F,0},dt,false,0)==5&&s.walkers[0].phase==1,"contact hurts and stuns snail");
    }
    for(float hz:{72.F,90.F,120.F}){
        GroundsRuntime plants;GroundsPlant p;p.actor=20;p.head=true;p.start_delay=0;p.clock=0;p.extend=.2F;p.attack_time=.5F;
        p.mouth_distance=1;p.mouth_radius=.2F;p.idle_radius=.01F;p.timings[0]={.5F,1};plants.plants.push_back(p);
        CharacterDraw plant;plant.actor_reference=20;plant.enabled=true;std::vector<CharacterDraw> actors{plant};MapEventGraph graph;
        auto run=[&](GroundsRuntime s,const std::vector<CollisionTriangle>& world,std::array<float,3> body){
            unsigned damage=0;for(unsigned f=0;f<unsigned(hz*3);++f)damage+=AdvanceGrounds(s,actors,graph,world,body,1/hz,false,0);return damage;};
        check(run(plants,floor,{0,.25F,1})>0,"stationary player in bite reach takes damage");
        check(run(plants,floor,{4,.25F,1})==0,"sideways dodge leaves clamped bite arc");
        auto walls=floor;walls.push_back(Tri({-5,0,.5F},{5,0,.5F},{5,5,.5F}));walls.push_back(Tri({-5,0,.5F},{5,5,.5F},{-5,5,.5F}));
        check(run(plants,walls,{0,.25F,1})==0,"plant cannot extend attack through closed scenery");
        check(RestoreGrounds(plants,SaveGrounds(plants)),"plant timing checkpoint accepted");
    }
    {
        // The short list around a walker answers its step tests exactly as the whole level does.
        std::uint32_t seed=7;const auto roll=[&](float low,float high){seed=seed*1664525U+1013904223U;return low+(high-low)*float(seed>>8)/16777215.F;};
        std::vector<CollisionTriangle> world;
        for(unsigned i=0;i<6000;++i){const std::array<float,3> a{roll(-12,12),roll(-4,3),roll(-12,12)};const float size=i%50?1.5F:20.F;
            const auto corner=[&]{return std::array<float,3>{a[0]+roll(-size,size),a[1]+roll(-size,size)*(i%3?.1F:1.F),a[2]+roll(-size,size)};};
            world.push_back(Tri(a,corner(),corner()));}
        unsigned blocked=0,floors=0;std::size_t kept=0;std::vector<std::vector<CollisionTriangle>> near;
        for(unsigned n=0;n<400;++n){
            auto g=Fixture();auto& w=g.walkers[0];w.speed=roll(.5F,10);w.radius=roll(.1F,.6F);w.height=roll(.05F,1);
            auto cast=Cast();cast[0].base_origin={roll(-10,10),roll(-2,2),roll(-10,10)};const float dt=roll(.005F,.05F);
            GatherWalkerCollision(g,cast,world,dt,near);kept+=near[0].size();
            const auto p=cast[0].base_origin;const float turn=roll(0,kTau),step=w.speed*dt,reach=step+w.radius+.002F;
            const std::array<float,3> dir{std::sin(turn),0,std::cos(turn)};
            const auto raised=AddVector(p,{0,std::max(.12F,w.height),0}),ahead=AddVector(raised,ScaleVector(dir,step));
            for(const auto& from:{raised,ahead}){const float all=BasicRayDistance(world,from,dir),some=BasicRayDistance(near[0],from,dir);
                check(all<reach?some==all:some>=reach,"short list blocks a walker exactly as the level does");blocked+=all<reach;}
            float a=0,b=0;const auto foot=AddVector(AddVector(p,ScaleVector(dir,step)),{0,.3F,0});
            const bool full=FindPropGroundBelow(world,foot,&a),part=FindPropGroundBelow(near[0],foot,&b);
            check(full==part&&(!full||a==b),"short list finds the same floor");floors+=full;
        }
        check(blocked>40&&blocked<760&&floors>40&&kept<400U*2000U,"the random level blocks some steps and the lists are short");
    }
    auto s=Fixture();check(TriggerGroundsPatrol(s,40)&&s.points.at(1).next==3,"opening gate reroutes next patrol segment");
    s.speech_next[752]=2;auto restored=Fixture();check(RestoreGrounds(restored,SaveGrounds(s))&&restored.points.at(1).next==3&&restored.speech_next[752]==2,"gate and dialogue state survive reload");
    const auto good=SaveGrounds(restored);check(!RestoreGrounds(restored,good+" junk")&&SaveGrounds(restored)==good,"corrupt save rejects transactionally");
    check(TriggerGroundsPatrol(s,50)&&s.walkers[0].target==2&&!TriggerGroundsPatrol(s,999),"authored patrol trigger selects destination");
    {
        CharacterDraw player;player.player=true;player.actor_reference=277;player.enabled=true;
        CharacterDraw fred;fred.actor_reference=751;fred.base_origin={5,0,0};
        std::vector<CharacterDraw> actors{player,fred};IntroCutscene scene;scene.object_name="cutscene8";
        GroundsRuntime speakers;speakers.scene_speakers["cutscene8"]=751;
        FaceGroundsCinematicTarget(scene,actors,speakers,277);check(std::abs(actors[0].yaw-kTau/4)<.0001F,"first frame faces Fred");
        actors[1].cutscene_offset={-5,0,5};FaceGroundsCinematicTarget(scene,actors,speakers,277);check(std::abs(actors[0].yaw)<.0001F,"camera follows live actor rather than spawn point");
        scene.harry_released=true;actors[1].cutscene_offset={-10,0,0};FaceGroundsCinematicTarget(scene,actors,speakers,277);check(std::abs(actors[0].yaw)<.0001F,"released player is not turned by cutscene helper");
        // The speaker comes from the authored tracks: the first non-Harry speech.
        IntroCutscene authored;authored.object_name="cutscene8";authored.tracks.resize(3);
        authored.tracks[0].actor_reference=277;authored.tracks[0].commands[0]="say harry1";
        authored.tracks[1].actor_reference=900;authored.tracks[1].camera=true;authored.tracks[1].commands[0]="say cam";
        authored.tracks[2].actor_reference=751;authored.tracks[2].commands[0]="moveto a";authored.tracks[2].commands[1]="Say Fred1";
        check(FirstCutsceneSpeaker(authored,277)==751&&FirstCutsceneSpeaker(IntroCutscene{},277)==0,"cutscene speaker derives from the first non-Harry line");
        // Opening walk: face the moveto being walked while only capture/sleep/moveto ran.
        IntroCutscene opening;CutsceneTrack harry;harry.actor_reference=277;
        harry.commands={"capture","sleep 1.0","","moveto cutmark27","moveto cutmark28","turnto cutmark3"};
        opening.locations={{1,"CutMark27",{1,0,0}},{2,"CutMark28",{2,0,0}}};
        for(unsigned next=0;next<8;++next){harry.next_command=next;const auto* loc=OpeningWalkTarget(opening,harry);
            check(next<4?loc&&loc->actor_reference==1:next==4?loc&&loc->actor_reference==2:loc==nullptr,"opening walk target matches the retail Harry script");}
        // First person skips exactly the two opening movetos, never a later walk.
        harry.commands[6]="moveto HarryPos1";
        check(!IsOpeningWalkCommand(harry,0)&&!IsOpeningWalkCommand(harry,1)&&!IsOpeningWalkCommand(harry,2)&&
              IsOpeningWalkCommand(harry,3)&&IsOpeningWalkCommand(harry,4)&&!IsOpeningWalkCommand(harry,5)&&
              !IsOpeningWalkCommand(harry,6)&&!IsOpeningWalkCommand(harry,99),"opening walk commands are cutmark27 and cutmark28 only");
        GroundsRuntime opening_grounds;opening_grounds.opening_scene_name="cutscene0";opening.object_name="CutScene0";
        check(SkipsFirstPersonOpeningWalk(kHogwartsGroundsMapId,opening_grounds,opening)&&
              !SkipsFirstPersonOpeningWalk(8,opening_grounds,opening)&&!SkipsFirstPersonOpeningWalk(10,opening_grounds,opening),
              "only Lev2_HogFront skips its first-person opening walk");
        // Frame one faces the speaker, not the walk back toward the castle door.
        std::vector<CharacterDraw> cast(2);cast[0].actor_reference=277;cast[0].player=true;
        cast[1].actor_reference=1223;cast[1].base_origin={0,0,5};
        opening.tracks={harry};opening.tracks[0].next_command=0;opening_grounds.scene_speakers.emplace("cutscene0",1223);
        opening.locations={{1,"CutMark27",{-5,0,0}},{2,"CutMark28",{2,0,0}}};
        FaceGroundsCinematicTarget(opening,cast,opening_grounds,277,kHogwartsGroundsMapId);
        check(std::abs(cast[0].yaw)<.0001F,"first-person HogFront opening faces Hagrid on frame one");
        FaceGroundsCinematicTarget(opening,cast,opening_grounds,277,8);
        check(std::abs(cast[0].yaw+kTau/4)<.0001F,"other grounds rows still face the opening walk");
    }
    check(chest::IsChest("hprops.goldchest")&&chest::RewardCardId("hprops.wcagrippa")==2&&chest::RewardCardId("hprops.wcgriffindor")==41,"gold chest and owned card IDs supported");
    {   // baseChar patrol: PauseAnim, bUseLookDir and the closest-point fallback.
        GroundsRuntime g;GroundsWalker w;w.actor=30;w.first=w.target=2;w.last=1;w.active=w.initial_active=true;w.speed=1;w.walk="walk";
        g.walkers.push_back(w);
        g.points[1]={1,2,{0,0,-1},0,"",""};
        g.points[2]={2,0,{0,0,1},.2F,"","clip"};g.points[2].use_look=true;g.points[2].look_yaw=1;
        g.points[3]={3,1,{0,0,1.5F},0,"",""};g.points[4]={4,0,{1.2F,0,1},0,"",""};g.points[4].link_tag="x";
        CharacterDraw hagrid;hagrid.actor_reference=30;hagrid.enabled=true;
        for(const auto* name:{"breathe","walk","clip"})hagrid.clips[name].duration=1;
        std::vector<CharacterDraw> actors{hagrid};MapEventGraph graph;bool paused=false;
        for(unsigned f=0;f<300&&!paused;++f){(void)AdvanceGrounds(g,actors,graph,floor,{8,2,8},1/90.F,false,0);paused=g.walkers[0].wait>0;}
        check(paused&&actors[0].active_clip=="clip"&&actors[0].desired_yaw==1,"pause plays PauseAnim and turns to lookdir");
        check(g.walkers[0].target==3&&g.walkers[0].last==2&&g.walkers[0].active,"point without a next patrol falls back to the closest one");
        const auto bank=SaveGrounds(g);auto restored=g;check(RestoreGrounds(restored,bank)&&restored.walkers[0].last==2,"LastNavP survives a checkpoint");
        std::istringstream tokens(bank);std::vector<std::string> fields;for(std::string t;tokens>>t;)fields.push_back(t);
        fields[1]="1";fields.erase(fields.begin()+6);std::string legacy;for(const auto& t:fields)legacy+=(legacy.empty()?"":" ")+t;
        restored=g;check(RestoreGrounds(restored,legacy)&&restored.walkers[0].last==restored.walkers[0].target,"version 1 grounds checkpoint still loads");
        for(unsigned f=0;f<400;++f)(void)AdvanceGrounds(g,actors,graph,floor,{8,2,8},1/90.F,false,0);
        check(g.walkers[0].active&&g.walkers[0].target!=0,"patrol keeps looping instead of stopping after one lap");
        g.walkers[0].link_tag="x";check(ClosestGroundsPatrolPoint(g,{0,0,1},1,2,"x")==4&&ClosestGroundsPatrolPoint(g,{0,0,1},1,2,"")==3,
            "PatrolPointLinkTag limits the fallback");
    }
    {   // Snail audio: stun plays snail_ouch1/2, only the slime trail plays snail_hit.
        auto snail=Fixture();auto actors=Cast();MapEventGraph graph;
        check(AdvanceGrounds(snail,actors,graph,floor,{0,.3F,0},1/90.F,false,0)==5&&!snail.sounds.empty()&&
            snail.sounds[0].first.starts_with("snail_ouch")&&snail.hurt_sound.empty(),"snail body contact plays its stun ouch");
        GroundsRuntime trail;trail.trails.push_back({{0,0,0},5});
        check(AdvanceGrounds(trail,actors,graph,floor,{0,.3F,0},1/90.F,false,0)==5&&trail.sounds.empty()&&trail.hurt_sound=="snail_hit_01",
            "trail contact names snail_hit for the damage step");
        ++trail.noise;(void)AdvanceGrounds(trail,actors,graph,floor,{0,.3F,0},1/90.F,false,0);
        check(trail.hurt_sound=="snail_hit_02","trail sound alternates between the two retail clips");
    }
    {   // SpawnThingy spawns on every Trigger.
        std::vector<BeanDraw> beans(2);beans[0].actor_reference=chest::SpawnedPickup(500);beans[0].source_actor=500;
        beans[1].actor_reference=chest::SpawnedPickup(501);beans[1].source_actor=501;beans[1].kind=2;
        ProgressSave p;RememberChallengeEvent(p,500);
        const auto first=SpawnRepeatPickup(beans,p,500);
        check(first&&beans[*first].actor_reference==chest::SpawnedPickup(500,1)&&beans[*first].source_actor==chest::SpawnedPickup(500,1),"second trigger adds a distinct bean");
        check(SpawnRepeatPickup(beans,p,500)==first&&beans.size()==3,"an unemitted repeat is reused");
        RememberChallengeEvent(p,beans[*first].actor_reference);
        const auto second=SpawnRepeatPickup(beans,p,500);
        check(second&&beans[*second].actor_reference==chest::SpawnedPickup(500,2),"third trigger adds another bean");
        check(!SpawnRepeatPickup(beans,p,501),"wizard cards are not duplicated");
        std::vector<BeanDraw> reloaded(beans.begin(),beans.begin()+2);RestoreSpawnRepeats(reloaded,p);
        check(reloaded.size()==3&&reloaded[2].actor_reference==chest::SpawnedPickup(500,1),"checkpoint recreates emitted repeats only");
        for(auto& bean:beans){bean.first=bean.source_actor==501?3U:0U;bean.count=3;}  // what CreateGpu checks after a LOAD
        reloaded.assign(beans.begin(),beans.begin()+2);RememberChallengeEvent(p,chest::SpawnedPickup(500,2));RestoreSpawnRepeats(reloaded,p);
        check(reloaded.size()==4&&ValidateAnimatedVertexLayout(std::vector<CharacterDraw>{},reloaded,0,6),"a level with restored repeats is still valid");
        check(chest::SpawnRepeat(chest::SpawnedPickup(500))==0&&chest::SpawnRepeat(chest::SpawnedPickup(500,7))==7&&
            chest::SpawnedPickup(500,8)==0&&chest::SpawnRepeat(0x30000000+100001)==-1,"spawn repeat ids are bounded");
    }
    {   // Mover DelayTime, sounds and AttachTag on plain movers.
        hpvr::wand::Hp1ActorVisualCensus census;census.status=hpvr::wand::Hp1ProfileStatus::ok;
        auto mover=CensusActor(70,"Engine.Mover","SSD");
        hpvr::wand::Hp1ClassDefaultProperty delay;delay.name="DelayTime";const float seconds=1.5F;delay.value.resize(4);std::memcpy(delay.value.data(),&seconds,4);
        hpvr::wand::Hp1ClassDefaultProperty open;open.name="OpeningSound";open.object_reference_serialized=true;open.object_path={"HPSounds","Hub2_sfx","Earth_Door_01"};
        mover.serialized_properties={delay,open};census.actors.push_back(mover);
        std::vector<DoorDraw> doors(1);doors[0].actor_reference=70;BindMoverAuthoring(doors,census);
        check(doors[0].delay==1.5F&&doors[0].sounds[0]=="Earth_Door_01"&&doors[0].sounds[1].empty(),"mover DelayTime and OpeningSound bound from census");
        doors[0].delay_pending=.7F;const float banked=SavedMoverHold(doors[0]);doors[0].hold=banked;RestoreMoverHold(doors[0]);
        check(banked<0&&std::abs(doors[0].delay_pending-.7F)<.0001F&&doors[0].hold==0,"pending DelayTime survives the checkpoint layout");
        doors[0].tag="ssd";doors[0].opening=true;doors[0].open_seconds=2;IntroCutscene scene;scene.object_name="cutscene8";CutsceneTrack fred;fred.actor_reference=751;
        check(std::abs(GroundsCrossingDelay(scene,fred,doors)-2.75F)<.001F,"twins wait for a delayed earth door");
        census.actors={CensusActor(1,"Engine.AttachMover","","fw"),CensusActor(2,"Engine.Mover","","FW"),CensusActor(3,"Engine.ParticleFX","Fw"),
            CensusActor(4,"Engine.Mover","fw"),CensusActor(5,"HProps.DragonStatue","Statue"),CensusActor(6,"Engine.Mover","","statue")};
        const auto attached=LoadMoverAttachments(census);
        check(attached.size()==2&&attached.at(3)==2&&attached.at(5)==6,"plain movers attach children; last parent wins; movers are not props");
        DoorDraw turn;turn.challenge=true;turn.placement.pivot_scene={1,0,0};turn.placement.meters_per_unit=.02F;
        turn.motion.pose.rotation_units={0,16384,0};
        const auto model=AttachedMoverModel(turn,{0,0,0});const std::array<float,3> v{2,.5F,1};
        std::array<float,3> moved{};for(unsigned i=0;i<3;++i)moved[i]=model[i]*v[0]+model[4+i]*v[1]+model[8+i]*v[2]+model[12+i];
        const auto expected=MoverPoint(turn,v);
        check(std::abs(moved[0]-expected[0])+std::abs(moved[1]-expected[1])+std::abs(moved[2]-expected[2])<.0001F&&
            std::abs(expected[0]-v[0])+std::abs(expected[2]-v[2])>.5F,"attached prop turns with its rotating pedestal");
    }
    {   // Ambient loop gains: the nearest emitter of each loop wins.
        const std::vector<AmbientLoopEmitter> emitters{{0,{0,0,0},10,1},{1,{20,0,0},4,.5F},{1,{22,0,0},4,1},{5,{0,0,0},10,1}};
        const auto gains=AmbientLoopGains<4>(emitters,{21,0,0});
        check(gains[0]==0&&std::abs(gains[1]-.5625F)<.0001F&&gains[2]==0,"ambient loop gains are positional per loop");
    }
    {   // One level-exit helper keyed by the retail stem.
        check(QuestLevelStem("Maps\\Lev2_HogFront.unr")=="lev2_hogfront"&&QuestLevelStem("Lev2_Inc_A")=="lev2_inc_a"&&
            FindQuestMapByStem("LEV2_HOGFRONT.UNR")->id==kHogwartsGroundsMapId,"exit stems normalise");
        check(FindQuestMap(kHogwartsGroundsMapId)->next_stem=="lev2_inc_a"&&FindQuestMapByStem("lev2_inc_a")->id==6&&
            UsesSharedLevelExit(kHogwartsGroundsMapId)&&!UsesSharedLevelExit(kHogwartsReturnMapId)&&IsShippedQuestMap(5)&&IsShippedQuestMap(6)==kShipFullCampaign,
            "map 5 exit stays the release end until Lev2_Inc_A ships");
    }
    if(argc>=2)OwnedGrounds(argv[1],checks);
    std::cout<<"GROUNDS_SCENE_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"GROUNDS_SCENE_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
