#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

int main(int argc,char** argv){try{
    unsigned checks=0;
    const auto check=[&](bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);};
    {
        PreDungeonRuntime empty;std::vector<CharacterDraw> actors;
        const auto step=AdvancePreDungeon(empty,actors,{},{0,0,0},10,{},.1F,false,0);
        check(!step.damage&&!step.beans_dropped&&!RestorePreDungeon(empty,"junk"),"unloaded runtime is inert");
        check(RestorePreDungeon(empty,SavePreDungeon(empty)),"empty runtime round trip");
    }
    {
        // The same rules on the other gnome rows: hide at the safespot, attack on sight,
        // steal beans, keep off walls and never leave the floor.
        using gnome_ambush::Phase;namespace wand=hpvr::wand;
        wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
        wand::Hp1ActorVisual gnome_actor,spot;
        gnome_actor.actor_reference=7;gnome_actor.object_name="tut1gnome0";gnome_actor.qualified_class_name="Tut1.Tut1Gnome";gnome_actor.location_serialized=true;
        wand::Hp1ClassDefaultProperty safe;safe.name="safespot";safe.text_value="HPoint0";safe.text_value_serialized=true;
        spot.actor_reference=9;spot.object_name="HPoint0";spot.qualified_class_name="HPBase.HPoint";spot.location_serialized=true;spot.location_unreal={200,0,0};
        gnome_actor.serialized_properties.push_back(safe);census.actors={gnome_actor,spot};
        hpvr_hp1_player_start_report start{};
        CharacterDraw draw;draw.actor_reference=7;draw.class_name="Tut1.Tut1Gnome";draw.enabled=true;
        for(const auto* name:{"breathe","runattackbite"})draw.clips[name].duration=1;
        std::vector<CharacterDraw> actors{draw};
        std::vector<CollisionTriangle> floor(2);
        floor[0].vertices={{{-40,0,-40},{40,0,-40},{40,0,40}}};floor[1].vertices={{{-40,0,-40},{40,0,40},{-40,0,40}}};
        for(auto& t:floor){t.minimum={-40,0,-40};t.maximum={40,0,40};t.normal={0,1,0};}
        GnomePack pack;
        check(LoadGnomePack(census,start,0,actors,pack)&&pack.run.gnomes.size()==1,"gnome pack loads from the census");
        const auto hidespot=pack.run.gnomes[0].state.hidespot;
        check(std::abs(std::hypot(hidespot[0],hidespot[2])-4)<.01F,"the safespot is 200 uu away in scene metres");
        std::array<float,3> harry{30,.84F,0};std::vector<loose_beans::Bean> none;
        const auto run=[&](float seconds,std::vector<std::array<float,3>>* dropped=nullptr){PreDungeonStep sum;
            for(float t=0;t<seconds;t+=.02F){const auto s=AdvanceGnomePack(pack,actors,floor,harry,2,none,.02F,dropped);sum.damage+=s.damage;sum.beans_dropped+=s.beans_dropped;}
            return sum;};
        (void)run(1);
        check(pack.run.gnomes[0].state.phase==Phase::Waiting&&PreDungeonOwnsGnome(pack.run,7)&&actors[0].active_clip=="breathe","waits for its Trigger");
        harry={-30,.84F,0};
        check(TriggerPackGnome(pack,7,harry),"Trigger wakes it");(void)run(3.5F);
        const auto at=pack.run.gnomes[0].state.position;
        check(pack.run.gnomes[0].state.phase==Phase::Lurking&&std::hypot(at[0]-hidespot[0],at[2]-hidespot[2])<.05F&&std::abs(at[1])<.05F,"runs to the safespot and lurks");
        harry=AddVector(at,{3,.84F,0});std::vector<std::array<float,3>> from;
        const auto bite=run(2,&from);
        check(bite.damage==2&&bite.beans_dropped==2&&from.size()==1,"attacks on sight: damage 2, Harry's two beans dropped once");
        harry=AddVector(at,{0,.84F,30});(void)run(8);
        check(pack.run.gnomes[0].state.phase==Phase::Lurking,"goes back into hiding after the theft");
        check(DefeatPreDungeonGnome(pack.run,7)&&!PreDungeonOwnsGnome(pack.run,7),"Flipendo hands it to gnome::Motion");
        ResetGnomePack(pack,actors,{7},{});check(pack.run.gnomes[0].state.phase==Phase::Hiding,"a woken gnome hides again after a restore");
        ResetGnomePack(pack,actors,{},{{7,1}});check(!PreDungeonOwnsGnome(pack.run,7),"a beaten gnome stays beaten");
        std::array<float,3> normal{};
        check(std::abs(LooseBeanTrace(floor,{0,1,0},{0,-1,0},&normal)-1)<1e-4F&&normal[1]>.99F&&std::isinf(LooseBeanTrace(floor,{0,1,0},{0,1,0},&normal)),
            "loose beans meet the floor");
    }
    {
        // QuestScene::State is not instantiable here, so check that both
        // CHALLENGE_WORLD writers append the PREDUNGEON block that
        // RestoreTransferredProgress requires on map 16.
        const auto directory=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
        const auto read=[&](const char* name){std::ifstream input(directory/name);check(input.good(),"scene source available");
            return std::string{std::istreambuf_iterator<char>(input),{}};};
        const auto scene=read("quest_scene.cpp"),runtime=read("quest_challenge_runtime.inl");
        const std::string append="if(IsPreDungeonQuestMap(state.map_id))physical<<' '<<std::quoted(SavePreDungeon(state.predungeon));";
        const auto authored=scene.find("void QuestScene::SaveCheckpoint(bool authored){");
        const auto authored_end=scene.find("saved.world_state=physical.str();",authored);
        check(authored!=std::string::npos&&authored_end!=std::string::npos&&
              scene.substr(authored,authored_end-authored).find(append)!=std::string::npos,"authored checkpoint writes the PREDUNGEON block");
        const auto initial=runtime.find("InitialChallengeWorldSnapshot(");
        const auto initial_end=runtime.find("return physical.str();",initial);
        check(initial!=std::string::npos&&initial_end!=std::string::npos&&
              runtime.substr(initial,initial_end-initial).find(append)!=std::string::npos,"initial snapshot writes the PREDUNGEON block");
        const auto restore=runtime.find("void QuestScene::RestoreTransferredProgress(");
        check(runtime.find("if(IsPreDungeonQuestMap(s.map_id)){std::string saved;in>>std::quoted(saved);",restore)!=std::string::npos,
              "restore reads the PREDUNGEON block");
        // The BlockAll walls join the static collision before collision_base,
        // and slave movers follow their master before the mover collision rebuild.
        const auto fences=scene.find("if(UsesPreDungeonBlockAll(map_id)&&!AppendBlockAllFences(quest_census,player_start,player_start_yaw,state.collision_triangles))");
        const auto walking=fences==std::string::npos?std::string::npos:scene.rfind("if(IsWalkingSpellMap(map_id)){",fences);
        check(fences!=std::string::npos&&walking!=std::string::npos&&
              scene.find("state.challenge.collision_base=",walking)>fences,
              "PreDungeon BlockAll walls are static collision (appended before collision_base)");
        const auto follow=runtime.find("if(IsPreDungeonQuestMap(s.map_id)&&FollowSlaveMovers(s.doors,s.world_audio.attachments))moved=true;");
        check(follow!=std::string::npos&&runtime.find("if(moved||c.collision_dirty)RebuildChallengeCollision();",follow)!=std::string::npos&&
              runtime.rfind("ObserveWorldMover(s.world_audio,d,{},s.last_player);",follow)!=std::string::npos,
              "slave movers follow after the door step and before the collision rebuild");
        // A Flipendo hit and every Dizzy entry of a row-16 gnome play its fall / dazed cue.
        const auto hit=runtime.find("if(IsPreDungeonQuestMap(s.map_id)){(void)DefeatPreDungeonGnome(s.predungeon,ref);");
        check(hit!=std::string::npos&&runtime.find("PreDungeonGnomeCue(s.predungeon,ref,gnome_ambush::Sound::Fall)",hit)!=std::string::npos,
              "the Flipendo hit plays the knockback fall cue");
        const auto advance=runtime.find("const auto pose=gnome::Advance(motion,waiting?0:step,timings,distance<gnome::kDizzyProximityMeters);");
        check(advance!=std::string::npos&&runtime.rfind("const auto before=motion.phase;",advance)!=std::string::npos&&
              runtime.find("if(IsPreDungeonQuestMap(s.map_id)&&!s.restoring)PlayPreDungeonGnomeSound(PreDungeonGnomeCue(s.predungeon,ref,PreDungeonDefeatedCue(before,motion.phase)),feet);",advance)!=std::string::npos,
              "the generic gnome path plays the stunned dazed cue on row 16");
        check(UsesPreDungeonBlockAll(kLev3PreDungeonMapId)&&std::ranges::none_of(std::array{0U,1U,2U,3U,4U,5U,6U,15U,17U},UsesPreDungeonBlockAll),
              "BlockAll walls are a PreDungeon row opt-in (shipped maps unchanged)");
    }
    {
        // Tut1Gnome knockback begin: fall1-5; stunned: dazed on entry and on each
        // 2 s downbreath loop that finds Harry within 200 uu (the Seated -> Dizzy re-entry).
        using gnome_ambush::Sound;
        check(PreDungeonDefeatedCue(gnome::Phase::Attack,gnome::Phase::Knockback)==Sound::Fall&&
              PreDungeonDefeatedCue(gnome::Phase::Knockback,gnome::Phase::Dizzy)==Sound::Dazed&&
              PreDungeonDefeatedCue(gnome::Phase::Seated,gnome::Phase::Dizzy)==Sound::Dazed&&
              PreDungeonDefeatedCue(gnome::Phase::Dizzy,gnome::Phase::Seated)==Sound::None&&
              PreDungeonDefeatedCue(gnome::Phase::Seated,gnome::Phase::Seated)==Sound::None&&
              PreDungeonDefeatedCue(gnome::Phase::Dizzy,gnome::Phase::Dizzy)==Sound::None,"defeated gnome cue per phase change");
        gnome::Motion m;(void)gnome::Hit(m);const gnome::Timings t{1,.5F,.5F};unsigned dazed=0;
        for(unsigned f=0;f<90*10;++f){const auto before=m.phase;(void)gnome::Advance(m,1/90.F,t,f<90*6);dazed+=PreDungeonDefeatedCue(before,m.phase)==Sound::Dazed;}
        check(dazed==3,"dazed on stunned entry, then every 2 s downbreath while Harry is near, none once he leaves");
        PreDungeonRuntime r;PreDungeonGnome g;g.actor=42;g.state=gnome_ambush::Make({0,0,0},{0,0,0},7);r.gnomes.push_back(g);
        std::set<std::string> falls,daze;unsigned silent=0;
        for(unsigned i=0;i<600;++i){falls.insert(PreDungeonGnomeCue(r,42,Sound::Fall));const auto d=PreDungeonGnomeCue(r,42,Sound::Dazed);if(d.empty())++silent;else daze.insert(d);}
        check(falls==std::set<std::string>{"fall1","fall2","fall3","fall4","fall5"}&&daze==std::set<std::string>{"dazed1","dazed2","dazed3"}&&
              silent>200&&silent<400,"fall Rand(5) and dazed Rand(6) with cases 3-5 silent");
        check(PreDungeonGnomeCue(r,43,Sound::Fall).empty()&&PreDungeonGnomeCue(r,42,Sound::None).empty(),"unknown gnome or no cue: silent");
    }
    {
        // A translating master carries its bSlave rider; a grid mover and an
        // unknown master are left alone.
        DoorDraw master,rider,grid;master.actor_reference=5;rider.actor_reference=7;grid.actor_reference=9;grid.grid=true;
        master.pivot={1,2,3};master.open_offset={0,2.24F,0};rider.pivot={1,2.5F,3};
        std::vector<DoorDraw> doors{master,rider,grid};
        const std::map<std::int32_t,std::int32_t> attachments{{7,5},{9,5},{11,5}};
        check(!FollowSlaveMovers(doors,attachments)&&doors[1].grid_offset==std::array<float,3>{},"master at rest: rider stays");
        doors[0].phase=.5F;
        check(FollowSlaveMovers(doors,attachments)&&std::abs(doors[1].grid_offset[1]-1.12F)<1e-5F&&doors[1].grid_offset[0]==0&&
              doors[2].grid_offset==std::array<float,3>{},"half-open master lifts the rider by half its KeyPos");
        check(std::abs(MoverPoint(doors[1],doors[1].pivot)[1]-(2.5F+1.12F))<1e-5F,"the rider draws at its carried position");
        check(!FollowSlaveMovers(doors,attachments),"no change, no collision rebuild");
        doors[0].phase=0;
        check(FollowSlaveMovers(doors,attachments)&&doors[1].grid_offset==std::array<float,3>{},"closing master brings the rider home");
    }
    if(argc==2){
        const std::filesystem::path root(argv[1]),map=root/predungeon::kPackagePath;
        hpvr::wand::Hp1PackageReadScope read_cache;
        hpvr_hp1_player_start_report start{};
        check(hpvr_hp1_load_player_start_utf8(map.string().c_str(),kMetersPerUnrealUnit,0,&start)==0,"owned PreDungeon player start");
        const float yaw=start.rotation_units[1]*kTau/65536;
        const auto census=hpvr::wand::inspect_hp1_actor_visuals(map);
        PreDungeonRuntime s;
        check(LoadPreDungeonRuntime(census,start,yaw,s)&&s.walkers.size()==3&&s.gnomes.size()==2&&s.parked.size()==6,"owned runtime loads");
        std::vector<CharacterDraw> actors;
        for(const auto& w:s.walkers){CharacterDraw a;a.actor_reference=w.actor;a.base_origin=w.spawn;
            for(const auto* clip:{"breathe","walk","look","fidget_1"})a.clips[clip].duration=1;actors.push_back(a);}
        for(const auto& g:s.gnomes){CharacterDraw a;a.actor_reference=g.actor;a.base_origin=g.spawn;
            for(const auto* clip:{"breath","runnormal","look","sidestep","runattackbite","tauntass"})a.clips[clip].duration=1;actors.push_back(a);}
        for(const auto& a:census.actors){
            const auto cls=AsciiFold(a.qualified_class_name);
            if(cls=="hub2.h2crabbe")check(!PreDungeonDrawsActor(s,cls,a.actor_reference),"parked Crabbe is not drawn");
            if(cls=="hog1.h202ron")check(PreDungeonDrawsActor(s,cls,a.actor_reference)&&PreDungeonDrawsActor(census,cls,a.actor_reference),"Ron is drawn");
        }
        const std::array<float,3> far_harry{0,1,0};
        const auto start_offsets=actors[0].cutscene_offset;
        for(unsigned f=0;f<90*5;++f)(void)AdvancePreDungeon(s,actors,{},far_harry,30,{},1/90.F,false,0);
        check(actors[0].cutscene_offset!=start_offsets,"patrol students walk");
        check(actors[3].cutscene_offset==std::array<float,3>{},"gnomes sleep until the door wakes them");
        const auto held=actors[0].cutscene_offset;
        (void)AdvancePreDungeon(s,actors,{},far_harry,30,{},1/90.F,true,0);
        check(actors[0].cutscene_offset==held,"cutscene freezes the students");
        check(WakePreDungeonGnome(s,s.gnomes[0].actor)&&!WakePreDungeonGnome(s,s.gnomes[0].actor)&&!WakePreDungeonGnome(s,1),"door event wakes a known gnome once");
        for(unsigned f=0;f<unsigned(90*2.5F);++f)(void)AdvancePreDungeon(s,actors,{},far_harry,30,{},1/90.F,false,0);
        const auto& g=s.gnomes[0].state;
        check(std::hypot(g.position[0]-g.hidespot[0],g.position[2]-g.hidespot[2])<.01F,"woken gnome runs to its HPoint safespot");
        const auto bank=SavePreDungeon(s);
        PreDungeonRuntime restored;check(LoadPreDungeonRuntime(census,start,yaw,restored)&&RestorePreDungeon(restored,bank)&&SavePreDungeon(restored)==bank,"PreDungeon checkpoint round trip");
        check(!RestorePreDungeon(restored,bank+" 1")&&SavePreDungeon(restored)==bank,"corrupt checkpoint rejected transactionally");
        // Harry walks into the lurking gnome with no walls in the way.
        PreDungeonStep hit;
        for(unsigned f=0;f<90*6&&!hit.damage;++f)hit=AdvancePreDungeon(s,actors,{},s.gnomes[0].state.hidespot,30,{},1/90.F,false,0);
        check(hit.damage==2&&hit.beans_dropped==3,"gnome bump hurts Harry and knocks out three beans");
        check(DefeatPreDungeonGnome(s,s.gnomes[0].actor)&&!gnome_ambush::Undefeated(s.gnomes[0].state),"Flipendo hands over to the knockback layer");
        ResetPreDungeon(s);check(s.gnomes[0].state.phase==gnome_ambush::Phase::Waiting,"reset restores the authored state");
        {   // the 27 BlockAll walls, the PeepHole rider, the gnome cue variants.
            std::vector<CollisionTriangle> walls;unsigned fences=0,boxes=0;
            check(AppendBlockAllFences(census,start,yaw,walls,&fences,&boxes)&&fences==27&&boxes==5&&walls.size()==22*12*2+5*4*2,
                  "27 BlockAll (5 CT_Box) become walking walls");
            auto set=blockers::LoadBlockers(census);
            check(set.valid&&set.blockers.size()==28,"27 BlockAll + BlockPlayer0 in the census");
            std::erase_if(set.blockers,[&](const blockers::Blocker& b){
                return std::ranges::any_of(census.actors,[&](const auto& a){return a.actor_reference==b.reference&&AsciiFold(a.qualified_class_name)=="engine.blockplayer";});});
            unsigned points=0;
            for(const auto& a:census.actors){
                const auto cls=AsciiFold(a.qualified_class_name);
                if(!a.location_serialized||(cls!="engine.playerstart"&&cls!="hpbase.cutmark"&&cls!="engine.patrolpoint"&&cls!="harrypotter.harry"&&
                   cls!="tut1.tut1fred"&&cls!="hog1.h202ron"&&cls!="hpbase.cutcamerapos"))continue;
                ++points;
                if(blockers::Blocked(set.blockers,{a.location_unreal.x,a.location_unreal.y,a.location_unreal.z},0))
                    std::cerr<<"inside_blockall="<<a.object_name<<'\n';
                check(!blockers::Blocked(set.blockers,{a.location_unreal.x,a.location_unreal.y,a.location_unreal.z},0),"no route point stands inside a BlockAll");
            }
            check(points>=1+12+14+1+1+1+11,"start, CutMarks, PatrolPoints, Harry, Fred, Ron and camera points checked");
            const auto attachments=world_audio::ResolveMoverAttachments(census);
            const auto named=[&](std::int32_t ref){for(const auto& a:census.actors)if(a.actor_reference==ref)return AsciiFold(a.object_name);return std::string{};};
            check(attachments.size()==1&&named(attachments.begin()->first)=="mover7"&&named(attachments.begin()->second)=="mover5",
                  "PeepHole Mover7 (bSlave) rides Frame Mover5");
            FrontAssets assets;
            check(LoadFrontAssets(root,&assets,kLev3PreDungeonMapId),"owned map-16 frontend assets");
            unsigned cues=0;
            for(const auto sound:{gnome_ambush::Sound::Spot,gnome_ambush::Sound::Hit,gnome_ambush::Sound::Laugh,gnome_ambush::Sound::Taunt,
                gnome_ambush::Sound::Jump,gnome_ambush::Sound::Pant,gnome_ambush::Sound::Fall,gnome_ambush::Sound::Dazed})
                for(unsigned v=0;v<gnome_ambush::VariantCount(sound);++v)if(const auto n=gnome_ambush::SoundName(sound,v);!n.empty()){
                    ++cues;check(GameplayDialogueIndex(assets,std::string(n)).has_value(),"every retail gnome cue variant is loaded");}
            check(cues==32,"32 gnome cues (spoth 4, hit 5, laugh 4, taunt 4, jump 3, pant 4, fall 5, dazed 3)");
            // Every retail cutscene line, Fred's three nags and the student bump lines load, the three Song
            // MusicEvents resolve, and the world audio holds every authored sound.
            for(const auto* line:{"RON_004","fred_george_new_1","fred_george_new_49","fred_george_new_66","fred_george_new_93",
                "fred_george_new_116","fred_george_new_148","fred_george_new_149","fred_george_new_153"})
                check(GameplayDialogueIndex(assets,line).has_value(),"cutscene speech is loaded");
            const auto fred=std::ranges::find_if(assets.bump_speech,[&](const auto& b){return named(b.actor_reference)=="tut1fred0";});
            check(fred!=assets.bump_speech.end()&&fred->lines.size()==3,"Fred's three bump nags");
            unsigned student_lines=0;
            for(const auto& b:assets.bump_speech)if(named(b.actor_reference).starts_with("gen_"))student_lines+=unsigned(b.lines.size());
            for(const auto& b:assets.bump_speech)for(const auto& l:b.lines)check(GameplayDialogueIndex(assets,l).has_value(),"every bump line has audio");
            check(student_lines>=8,"the standing students' bump lines");
            const auto music=std::ranges::count_if(assets.music_cues,[](const auto& m){return m.music_index>=0;});
            check(music==3,"MU1/MU2 Crabbe_Goyle2 and the padlock Phoenix MusicEvent resolve");
            WorldAudioRuntime world;
            check(LoadWorldAudio(root,map,census,start,yaw,world)&&world.static_emitters.size()==7&&world.loop_bank.size()==2,
                  "world audio: 5 AmbientSound S_GEN_torch2 + the 2 fireplace Fire01 torch_small1 loops");
            std::set<std::string> keys;for(const auto& [key,index]:world.event_clips)keys.insert(AsciiFold(key));
            for(const auto* name:{"statue_gregory2","statue_witch1","armour_clinks_03","spawn_flash","amb_ghost2","amb_ghost3",
                "secret_painting_slides_open","magic_mirror_ripple","painting_opens","wood_door_open2","wood_door_close2","s_gen_dooropen_latch"})
                check(std::ranges::any_of(keys,[&](const std::string& k){return k==name||k.ends_with(std::string(".")+name);}),"authored SpecialEvent/Mover sound is in the world bank");
            check(world.attachments==attachments,"the scene's world audio carries the PeepHole attachment");
            std::cout<<"owned_predungeon_w7=PASS fences="<<fences<<" boxes="<<boxes<<" route_points="<<points<<" gnome_cues="<<cues<<'\n';
        }
        std::cout<<"owned_predungeon_scene=PASS\n";
    }
    std::cout<<"PREDUNGEON_SCENE_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"PREDUNGEON_SCENE_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
