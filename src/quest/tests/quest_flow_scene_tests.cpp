// Campaign flow: retail BaseCam cutscene legs, the authored checkpoint
// gate, restored/staged guards, hub4 Peeves, placed-Harry spawns and captured walks,
// CT_Box volumes of row 1, the star award, story book 6 and the finale props.
// argv[1] = owned game root (optional) for the census checks.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;

namespace {
unsigned checks=0;
void Check(bool value,const std::string& why){++checks;if(!value)throw std::runtime_error(why);}
bool Near(float a,float b,float e=1e-3F){return std::abs(a-b)<=e;}

void TestCamera(){
    using namespace campaign_flow;
    // Lev4_Sneak2 CutScene26: PotCam0 -> CamPos0 is about 175 m; retail closes on it in ln(d/prox)/2 s.
    const float leg=CameraLegSeconds(175,1,kNormalCameraProx);
    Check(leg>3&&leg<3.5F,"a level-long leg takes about three seconds, not twenty");
    Check(CameraLegSeconds(175,.2F,kNormalCameraProx)>4.9F*leg,"CamSpeed .2 is five times slower");
    Check(CameraLegSeconds(.1F,1,kNormalCameraProx)==.05F,"inside CutCameraProx the cue is immediate");
    Check(CameraLegSeconds(10,1,200)<CameraLegSeconds(10,1,15),"CamProx ends the leg early");
    Check(CameraLegShare(0,10,15)==0&&Near(CameraLegShare(1,10,15),1),"the leg starts and ends on its marks");
    Check(CameraLegShare(.25F,10,15)>.5F,"the approach is front-loaded (exponential)");
    float last=0;for(int i=1;i<=100;++i){const float f=CameraLegShare(i/100.F,40,15);Check(f>=last&&f<=1.0001F,"monotonic");last=f;}
    IntroCutscene scene;SeedRetailCutsceneCamera(scene,{1,2,3},0);
    Check(scene.camera_position_valid&&Near(scene.camera_position[2],3+1.6F)&&Near(scene.camera_position[0],1),"a shot without a camera starts 80 uu behind Harry");
    const auto first=scene.camera_position;SeedRetailCutsceneCamera(scene,{9,9,9},1);
    Check(scene.camera_position==first,"an authored Teleport is never overridden");
    Check(!UsesRetailCutsceneCamera(0)&&!UsesRetailCutsceneCamera(5)&&UsesRetailCutsceneCamera(6)&&UsesRetailCutsceneCamera(28),"rows 0-5 keep their approved shots");
}
void TestGate(){
    campaign_flow::CheckpointGate gate;
    Check(!gate.Ready(true,.1F,{1,2,3},.5F),"the scene tail holds the checkpoint");
    Check(!gate.Ready(true,.1F,{4,5,6},.9F)&&gate.player==std::array<float,3>{1,2,3}&&gate.yaw==.5F,"the pose is the one at release");
    Check(gate.Ready(false,.1F,{7,8,9},1),"the scene ended: commit");
    gate.Reset();Check(gate.Ready(false,.1F,{7,8,9},1)&&gate.player[0]==7,"no scene: immediate, fresh pose");
    gate.Reset();gate.Release({3,2,1},2);Check(gate.Ready(false,.1F,{7,8,9},1)&&gate.player[0]==3&&gate.yaw==2,"a skipped scene commits the released pose");
    gate.Reset();float t=0;while(!gate.Ready(true,.1F,{},0)&&t<60)t+=.1F;
    Check(t>9&&t<11,"a decorative tail holds it ten seconds at most");
    gate.Reset();Check(!gate.CommitBeforeScene(),"an opening that never gave control saves nothing before its next scene");
    gate.Release({1,1,1},0);Check(!gate.CommitBeforeScene(),"nor does a scene chained in the frame of the release");
    Check(!gate.Ready(true,.1F,{2,2,2},0)&&gate.CommitBeforeScene()&&gate.player[0]==1,"a new scene during the tail is preceded by the save");
    gate.Reset();gate.Book({5,5,5},1);Check(gate.CommitBeforeScene()&&gate.player[0]==5,"a touched book saves before a scene started in the same frame");
    Check(campaign_flow::HealthLoss(5)==10&&campaign_flow::HealthLoss(60)==100&&campaign_flow::SavedHealth(5)==50&&campaign_flow::SavedHealth(50)==50&&campaign_flow::SavedHealth(80)==80,"SaveSelectedSlot tops health up to half");
}
void TestRows(){
    for(const unsigned id:{4U,6U,7U,8U,11U,12U,15U,16U,17U,18U,20U,22U,23U,24U,27U,28U})
        Check(UsesPlacedHarrySpawn(id),"row "+std::to_string(id)+" spawns at the placed Harry");
    for(const unsigned id:{0U,1U,2U,3U,5U,9U,10U,13U,14U,19U,21U,25U,26U,29U})
        Check(!UsesPlacedHarrySpawn(id),"row "+std::to_string(id)+" keeps its own start");
    Check(StarsTriggerAwardsHousePoints(1)&&StarsTriggerAwardsHousePoints(3)&&ExitStarsTrigger(1)==5628&&ExitStarsTrigger(3)==2019&&!ExitStarsTrigger(7),
        "stars are paid at the StarsTrigger");
    Check(InterludeStoryBook(28)==6&&!InterludeStoryBook(29)&&!InterludeStoryBook(0)&&!InterludeStoryBook(22),"only Lev5_Final plays a map story book");
    ProgressSave p;p.map_id=1;p.challenge_stars=8;
    const auto points=[](const ProgressSave& s){return s.house_points[campaign::kGryffindor];};
    const auto before=points(p);
    Check(points(campaign::TravelProgress(p,*FindQuestMap(2),0,1.6F))==before+20,"an old save that never got its award is paid on the exit");
    p.activated_events={5628};
    Check(points(campaign::TravelProgress(p,*FindQuestMap(2),0,1.6F))==before,"paid at the trigger: the exit adds nothing");
}
void TestGuards(){
    SneakRuntime runtime;
    std::vector<CharacterDraw> draws(1);draws[0].actor_reference=9;
    Check(ReconcileRestoredGuards(runtime,draws,{0,0,0})==0,"no bank: nothing to reconcile");
    PlaceCapturedGuards(runtime,draws);
}
void TestPropSceneJoins(){
    IntroCutscene running;running.playing=true;CutsceneTrack harry;harry.actor_reference=7;harry.commands[0]="capture";running.tracks={harry};
    IntroCutscene fire;CutsceneTrack flame;flame.actor_reference=40;flame.commands[1]="teleport cutmark34";flame.commands[2]="sleep 11";flame.commands[3]="teleport cutmark33";
    fire.tracks={flame};fire.locations={{1,"cutmark34",{1,2,3}}};
    auto scene=running;
    Check(JoinPropScene(scene,fire,7)&&scene.tracks.size()==2&&scene.locations.size()==1,"a prop scene joins the running one");
    Check(!JoinPropScene(scene,fire,7),"once");
    auto talk=fire;talk.tracks[0].commands[4]="say 124Hagrid5";scene=running;
    Check(!JoinPropScene(scene,talk,7)&&scene.tracks.size()==1,"a scene that speaks keeps its turn");
    auto moves=fire;moves.tracks[0].actor_reference=7;Check(!JoinPropScene(scene,moves,7),"and so does one with Harry");
    scene.playing=false;Check(!JoinPropScene(scene,fire,7),"nothing to join without a running scene");
}
void TestPeeves(){
    Hub4PeevesRuntime p;Hub4PeevesRuntime::Entry e;
    e.route.actor_reference=7;e.route.tag="peeves";e.route.start={0,0,0};e.route.points={{300,0,0},{300,400,0}};
    p.entries.push_back(e);
    std::vector<CharacterDraw> draws(1);auto& d=draws[0];d.actor_reference=7;d.clips["fly"].duration=1;d.clips["breathe"].duration=1;
    d.collision_radius=.4F;d.collision_min_y=0;d.collision_max_y=1;
    SneakRuntime frame;IntroCutscene scene;scene.playing=true;scene.tracks.emplace_back();scene.tracks[0].actor_reference=7;
    Check(!TriggerHub4Peeves(p,"peeves",&scene),"a captured Peeves ignores Trigger");
    scene.playing=false;
    Check(TriggerHub4Peeves(p,"peeves",&scene),"free Peeves starts his patrol");
    Check(AdvanceHub4Peeves(p,.01F,draws,frame,{0,.5F,0},scene)==5,"Bump: 5 damage");
    Check(AdvanceHub4Peeves(p,.01F,draws,frame,AddVector(d.cutscene_offset,{0,.5F,0}),scene)==0,"one second deaf to bumps");
    scene.playing=true;const auto held=d.cutscene_offset;
    Check(AdvanceHub4Peeves(p,.5F,draws,frame,{50,0,50},scene)==0&&d.cutscene_offset==held,"a scene that casts him owns the draw");
}
void TestEndGamePanels(){
    // The folio and the credits must have baked geometry, or the ending is a black screen.
    QuestFrontEnd front;front.assets.map_id=29;front.assets.font=1;front.assets.white=2;
    front.assets.credits={{"HARRY POTTER",true},{"",false},{"A CREDIT LINE",false}};
    std::map<std::string,std::size_t> baked;
    const auto emit=[&](const std::string& key,const std::vector<FrontQuad>& quads){baked.emplace(key,quads.size());};
    BakeEndGamePanels(front,emit);
    for(bool secret:{false,true}){front.ShowEndGameFolio(secret);
        for(front.card_page=0;front.card_page<cards::kFolioPageCount;++front.card_page)Check(baked.contains(front.DrawKey()),"folio page is baked");}
    front.ShowCredits();
    std::set<std::string> rolled;
    for(float t=0;t<flow::CreditsPassSeconds(front.assets.credits);t+=.1F){front.credits_time=t;
        DrawCreditsRoll(front,[&](const std::string& key,float y){Check(baked.contains(key)&&baked[key]>0&&y>=0&&y<460,"credit line is baked");rolled.insert(key);});}
    Check(baked.contains(kCreditsPageKey)&&rolled.size()==2,"both written lines roll past");
    front.assets.credits.clear();baked.clear();BakeEndGamePanels(front,emit);Check(baked[kCreditsPageKey]>1,"THE END without hpcredits.int");
    front.assets.map_id=28;baked.clear();BakeEndGamePanels(front,emit);Check(baked.empty(),"other rows bake nothing");
}
void TestMeshRestore(const hpvr::wand::Hp1ActorVisualCensus& census){
    // Lev5_Final CutScene16: the checkpoint remembers that the turban is off (activated_events).
    meshswap::Table table;Check(table.Load(census),"map 28 mesh swaps load");
    const auto plan=mesh_variants::Plan(table,mesh_variants::FiredTags(census));
    Check(plan.size()==1&&plan[0].mesh.ends_with("skvoldemort_almesh"),"Voldemort's face is the one cooked swap");
    const auto swap=std::ranges::find_if(table.swaps(),[&](const auto& t){return t.target==plan[0].target&&t.mesh==plan[0].mesh;});
    Check(swap!=table.swaps().end(),"its trigger is known");
    ProgressSave p;p.activated_events={swap->actor};const auto target=plan[0].target;
    RestoreMeshSwaps(table,p);Check(mesh_variants::Wanted(plan,table,target)==plan[0].reference,"a save after the reveal shows the face");
    RestoreMeshSwaps(table,{});Check(mesh_variants::Wanted(plan,table,target)==0,"a save before it shows the turban");
}
void TestOldCharacterBank(){
    // A Lev5_Final save from before the reveal was cooked lacks Voldemort's face and any other cook variant.
    std::vector<CharacterDraw> draws(3);
    draws[0].actor_reference=397;draws[1].actor_reference=mesh_variants::kReferenceBase+397*8;draws[1].enabled=false;
    draws[2].actor_reference=gameplay_visuals::MeshVariantReference(783,0);draws[2].enabled=false;
    std::istringstream old("1 397 1 .5 1 2 3");
    Check(ReadCheckpointCharacters(old,draws,false)&&draws[0].cutscene_offset==std::array<float,3>{1,2,3}&&!draws[1].enabled&&!draws[2].enabled,
        "a save without the cooked variants loads and leaves them hidden");
    draws[1].actor_reference=398;std::istringstream missing("1 397 1 .5 1 2 3");
    Check(!ReadCheckpointCharacters(missing,draws,false),"a save without a placed character is still refused");
}
void TestDialogueBase(){
    // Book 6 is one page shorter than the opening book: gameplay clips follow the pages of THIS map.
    FrontAssets a;for(const char* name:{"first","spell_dud","second"}){hpvr::wand::Hp1MpegSound s;s.object_name=name;a.gameplay_audio.push_back(s);}
    for(const std::size_t pages:{std::size_t{14},std::size_t{13}}){a.story.resize(pages);
        Check(GameplayDialogueIndex(a,"First")==5+pages&&GameplayDialogueIndex(a,"second")==6+pages&&!GameplayDialogueIndex(a,"spell_dud"),"clip index follows the story length");
        Check(subtitles::GameplayDialogueName(a,6+pages)=="second"&&6+pages<ExpectedSceneAudioClipCount(a),"the inverse agrees and the last clip is in range");}
}

struct Owned {
    hpvr::wand::Hp1ActorVisualCensus census;hpvr_hp1_player_start_report start{};float yaw=0;ChallengeRuntime challenge;std::int32_t harry=0;
    std::vector<CharacterDraw> cast;
};
bool LoadOwned(const std::filesystem::path& root,unsigned id,Owned& o){
    const auto* map=FindQuestMap(id);const auto package=root/map->package_path;
    o.census=hpvr::wand::inspect_hp1_actor_visuals(package);
    if(o.census.status!=hpvr::wand::Hp1ProfileStatus::ok||hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&o.start)!=0)return false;
    o.yaw=o.start.rotation_units[1]*kTau/65536;
    if(!LoadChallengeMetadata(o.census,o.start,o.yaw,o.challenge,map->counts.challenge_scenes,HasReturnBattle(id)||HasGroundsRuntime(id)||UsesSharedLevelExit(id),
        UsesSharedLevelExit(id),UsesRetailDispatcherDelays(id)))return false;
    o.harry=map->harry_actor?map->harry_actor:campaign::CensusHarryActor(o.census);
    for(const auto& a:o.census.actors)if(a.actor_reference==o.harry){CharacterDraw d;d.actor_reference=a.actor_reference;d.base_origin=ActorLocalPosition(a,o.start,o.yaw);o.cast.push_back(d);}
    return true;
}
void TestStagedGuard(const Owned& o){
    // A guard that a scene has turned is banked facing the way he is drawn.
    SneakRuntime runtime;std::vector<CharacterDraw> draws;
    const std::array<float,3> origin{o.start.position_m[0],o.start.position_m[1],o.start.position_m[2]};
    Check(LoadSneakRuntime(runtime,o.census,draws,origin,o.yaw)&&!runtime.session.world().guards().empty(),"Lev4_Sneak has guards");
    const auto placed=runtime.session.world().guards().front();
    CharacterDraw d;d.actor_reference=placed.actor_reference;d.base_origin=runtime.ToScene(placed.spawn);
    d.base_yaw=authored_pose::MeshYawRadians(o.yaw,placed.spawn_yaw);d.cutscene_offset={1,0,2};
    for(const float turn:{.5F,1.571F,-2.F}){
        d.yaw=d.base_yaw+turn;draws={d};runtime.captured={placed.actor_reference};
        PlaceCapturedGuards(runtime,draws);
        const auto g=*std::ranges::find(runtime.session.world().guards(),placed.actor_reference,&std::decay_t<decltype(placed)>::actor_reference);
        Check(std::abs(std::remainder(authored_pose::MeshYawRadians(o.yaw,g.yaw)-d.yaw,kTau))<1e-3F,"the banked yaw is the drawn yaw");
        const auto delta=SubtractVector(runtime.ToScene(g.location),AddVector(d.base_origin,d.cutscene_offset));
        Check(DotVector(delta,delta)<1e-4F,"and so is the place");
    }
}
void TestOwned(const std::filesystem::path& root){
    {   Owned o;Check(LoadOwned(root,16,o),"Lev3_PreDungeon loads");
        const auto spawn=FlowPlacedSpawn(o.census,o.cast,o.harry,o.yaw);
        Check(spawn.valid&&Near(spawn.feet[0],-.84F,.02F)&&Near(spawn.feet[2],6.43F,.02F),"map 16 starts at harry0 behind the stage-left doors");
        (void)MarkCapturedWalkTriggers(o.challenge,o.harry,spawn.feet);
        const auto zone=std::ranges::find_if(o.challenge.spatial,[](const auto& z){return z.captured_walk&&z.event=="mu1";});
        Check(zone!=o.challenge.spatial.end(),"his walk touches the MU1 music trigger");}
    {   Owned o;Check(LoadOwned(root,22,o),"Lev4_Sneak loads");
        const auto spawn=FlowPlacedSpawn(o.census,o.cast,o.harry,o.yaw);
        Check(spawn.valid&&Near(spawn.feet[0],4.69F,.02F)&&Near(spawn.feet[2],-3.91F,.02F),"map 22 starts at InvisibleHarry0");
        TestStagedGuard(o);}
    {   Owned o;Check(LoadOwned(root,1,o),"Lev_Tut1b loads");
        HonorTouchBoxes(o.census,o.challenge,o.yaw);unsigned boxes=0;
        for(const auto& a:o.census.actors)for(const auto& z:o.challenge.spatial)if(z.reference==a.actor_reference&&z.box){
            const auto name=AsciiFold(a.object_name);
            if(name=="cutscene3"||name=="cutscene54"){++boxes;Check(Near(z.radius,5.2F)&&Near(z.width,.4F),name+" is a 260x20 uu slab");}}
        Check(boxes==2,"CutScene3 and CutScene54 are CT_Box");}
    {   Owned o;Check(LoadOwned(root,11,o),"Lev2_Fire2 loads");
        const auto exit=std::ranges::find_if(o.census.actors,[](const auto& c){return AsciiFold(c.object_name)=="cutscene0";});
        Check(exit!=o.census.actors.end(),"map 11 has its exit scene");
        const auto zone=std::ranges::find(o.challenge.spatial,exit->actor_reference,&ChallengeSpatial::reference);
        Check(zone!=o.challenge.spatial.end()&&zone->box&&Near(zone->radius,10.0F)&&Near(zone->width,4.2F),"the exit of map 11 is the authored 500x210 uu box");}
    for(const unsigned id:{6U,27U,28U}){Owned o;Check(LoadOwned(root,id,o),"row loads");
        unsigned on_load=0;for(const auto& [ref,scene]:o.challenge.scenes)on_load+=scene.play_on_load;
        std::cout<<"map "<<id<<" play_on_load="<<on_load<<'\n';
        if(id==27)Check(on_load==1,"Lev5_Chess has one level-load scene (CutScene0)");
        if(id==28)TestMeshRestore(o.census);}
    FrontAssets front;Check(LoadFrontAssets(root,&front,28),"front assets of map 28: "+front.error);
    Check(front.story.size()==13&&AsciiFold(front.story[0].dialogue_name).starts_with("storybook"),"book 6 has 13 narrated pages");
    for(const auto& page:front.story)Check(!page.subtitle.empty()&&page.voice.status==hpvr::wand::Hp1ProfileStatus::ok,"every page is written and voiced");
    FrontAssets opening;Check(LoadFrontAssets(root,&opening,0)&&opening.story.size()==14,"map 0 keeps the opening book");
    // The whole interlude on the front end: 250 beans and 24 cards earn card 100 after StoryBook31.
    QuestFrontEnd ui;ui.assets=front;ui.BeginGame();
    flow::FrontendFlow flow_state;std::vector<std::string> names;for(const auto& page:front.story)names.push_back(page.dialogue_name);
    (void)flow_state.OnStoryBook(1,6,names,std::vector<float>(13,1.0F),ui.progress);
    unsigned cards=0,closed=0,pages=1;
    for(int i=0;i<100000&&flow_state.mode()==flow::FrontendFlow::Mode::story_book;++i)
        for(const auto& c:flow_state.Tick(1/72.F,{300,24},0)){cards+=c.action==flow::FlowAction::award_secret_card;closed+=c.action==flow::FlowAction::complete_relay;
            if(c.action==flow::FlowAction::page_turned){++pages;ui.ShowInterludePage(c.page);Check(!ui.Quads().empty()&&ui.PausesWorld()&&!ui.PausesAudio(),"page is drawn, world paused, voice on");}}
    Check(pages==13&&cards==1&&closed==1,"13 pages, card 100, then the relay completes");
    Check(ui.Input(0,true,false)==FrontAction::InterludeNext,"the trigger asks the flow for the next page");
    ui.BeginGame();Check(!ui.story_interlude&&!ui.Visible(),"the panel closes");
}
}  // namespace

int main(int argc,char** argv){try{
    TestCamera();TestGate();TestRows();TestGuards();TestPropSceneJoins();TestPeeves();TestEndGamePanels();TestOldCharacterBank();TestDialogueBase();
    if(argc>1)TestOwned(argv[1]);
    std::cout<<"PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
