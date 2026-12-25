#include "hpvr/quest_frontend.h"
#include "hpvr/quest_ambient_audio_plan.h"
#include "hpvr/quest_level_select.h"
#include "hpvr/quest_performance.h"
#include <iostream>
#include <fstream>
#include <cmath>
#include <string_view>
#include <set>
int main(int argc,char**argv){
 unsigned map_id=hpvr::quest::kIntroductionMapId;
 // Trailing options, in any order:
 //  --developer   (developer cooks/smokes only, never the installer) also accepts
 //                developer-preview rows for --map, like hpvr_quest_prepare_assets --developer.
 //  --world-audio (PCVR installs only) also plans the map's MPEG world-audio clips
 //                (mover / SpecialEvent one-shots, positional loops); Quest decodes
 //                them at runtime, so its plan stays unchanged.
 bool developer=false,world_audio=false;
 while(argc>=4){
  const std::string_view last(argv[argc-1]);
  if(last=="--developer"&&!developer)developer=true;
  else if(last=="--world-audio"&&!world_audio)world_audio=true;
  else break;
  --argc;
 }
 if(developer)hpvr::quest::SetDeveloperQuestMaps(true);
 bool valid=argc==3;
 if(argc==4&&std::string_view(argv[3])=="--challenge"){
  map_id=hpvr::quest::kFlipendoChallengeMapId;valid=true;
 }
 if(argc==5&&std::string_view(argv[3])=="--map"){
  for(const auto& map:hpvr::quest::kQuestMaps)
   if((map.shipped||(developer&&hpvr::quest::IsReachableQuestMap(map.id)))&&std::to_string(map.id)==argv[4]){map_id=map.id;valid=true;break;}
 }
 if(!valid){
  std::cerr<<"usage: hpvr_quest_frontend_probe <owned-root> <output> [--challenge | --map <0|1|2>] [--developer] [--world-audio]\n";return 2;
 }
 hpvr::quest::QuestFrontEnd f;
 if(!hpvr::quest::LoadFrontAssets(argv[1],&f.assets,map_id)){std::cerr<<f.assets.error;return 3;}
 if(map_id==hpvr::quest::kHogwartsReturnMapId){
  const auto& scroll=f.assets.scroll_pickup;
  if(scroll.status!=hpvr::wand::Hp1ProfileStatus::ok||scroll.samples.empty()||
     scroll.object_name!="pickup_page"||std::ranges::any_of(f.assets.gameplay_audio,
       [](const auto& clip){return clip.object_name=="pickup_page";})){
   std::cerr<<"Scroll pickup must load as original PCM, not an MPEG cache entry\n";return 3;
  }
  std::cout<<"SCROLL_PCM=PASS samples="<<scroll.samples.size()<<" rate="<<scroll.sample_rate<<'\n';
 }
 f.progress.map_id=map_id;
 const std::filesystem::path output(argv[2]);std::filesystem::create_directories(output);
 std::ofstream plan(output/"audio-plan.tsv");
 auto emit=[&](const auto& source,bool stereo){
  auto key=hpvr::quest::AudioCacheName(source,stereo);
  std::ofstream out(output/(key+".mp2"),std::ios::binary);
  out.write(reinterpret_cast<const char*>(source.encoded_bytes.data()),source.encoded_bytes.size());
  plan<<key<<'\t'<<(stereo?2:1)<<'\n';
 };
 for(const auto&p:f.assets.story)emit(p.voice,false);
 for(const auto&m:f.assets.music)emit(m,true);
 for(const auto&m:f.assets.gameplay_audio)emit(m,false);
 // Authored ambient emitters (kMapAuthoredAmbientLoops) whose
 // sounds are MPEG need a PCM cache too; PCVR has no runtime MPEG decoder.
 {
  std::set<std::string> planned;
  for(const auto&p:f.assets.story)planned.insert(hpvr::quest::AudioCacheName(p.voice,false));
  for(const auto&m:f.assets.gameplay_audio)planned.insert(hpvr::quest::AudioCacheName(m,false));
  std::string ambient_error;
  const auto ambient=hpvr::quest::AuthoredAmbientMpegLoops(argv[1],map_id,&ambient_error);
  if(!ambient_error.empty()){std::cerr<<"Authored ambient loops: "<<ambient_error<<'\n';return 3;}
  std::size_t added=0;
  for(const auto&loop:ambient)if(planned.insert(hpvr::quest::AudioCacheName(loop,false)).second){emit(loop,false);++added;}
  if(hpvr::quest::PlaysAuthoredAmbientLoops(map_id))std::cout<<"AMBIENT_LOOPS=PASS mpeg="<<ambient.size()<<" planned="<<added<<'\n';
  // Rows after chapter one always plan them (developer PCVR data roots);
  // --world-audio plans them on any row (PCVR installs).
  if(world_audio||hpvr::quest::PlansWorldAudioCache(map_id)){
   std::string world_error;
   const auto world=hpvr::quest::WorldAudioMpegClips(argv[1],map_id,&world_error);
   if(!world_error.empty()){std::cerr<<"World audio: "<<world_error<<'\n';return 3;}
   std::size_t world_added=0;
   for(const auto&clip:world)if(planned.insert(hpvr::quest::AudioCacheName(clip,false)).second){emit(clip,false);++world_added;}
   std::cout<<"WORLD_AUDIO=PASS map="<<map_id<<" mpeg="<<world.size()<<" planned="<<world_added<<'\n';
  }
 }
 auto image=[&](const std::string& name,bool hud=false,int boss_hits=-1){
  std::vector<unsigned char> pixels(640*480*3,0);
  auto quads=hud?f.HudQuads(14,true):f.Quads();
  if(boss_hits>=0){const auto boss=f.PeevesHealthQuads(static_cast<unsigned>(boss_hits),true);quads.insert(quads.end(),boss.begin(),boss.end());}
  if(hud){
   const auto badge=f.HousePointQuads();quads.insert(quads.end(),badge.begin(),badge.end());
   unsigned value=165,place=0;
   do{const auto digit=f.HousePointQuads(static_cast<int>(value%10),place++,3);quads.insert(quads.end(),digit.begin(),digit.end());value/=10;}while(value);
  }
  if(hud&&map_id==hpvr::quest::kBroomstickTrainingMapId){
   for(const auto& [key,element]:f.LevelHudBakes())  // BroomHud sample
    if(key=="hoop_bar_33"||key=="hoop_count_27"||key=="timer_bar_120")quads.insert(quads.end(),element.begin(),element.end());
  }
  if(f.screen==hpvr::quest::FrontScreen::Vr&&!hud)for(bool scale:{false,true}){
   const auto values=f.VrValueQuads(scale?f.vr.render_scale:f.vr.ssr,scale);quads.insert(quads.end(),values.begin(),values.end());}
  if(f.screen==hpvr::quest::FrontScreen::Debug&&!hud){
   // Layout-only preview. N/A is deliberate: these are not headset measurements.
   const auto lines=hpvr::quest::PerformanceLines({});
   for(unsigned row=0;row<lines.size();++row){float x=40;
    for(unsigned char ch:lines[row]){if(ch!=' ')quads.push_back({x,float(150+row*26),9,12.6F,
      float(ch%16*16+2)/256,float(ch/16*16+2)/256,5.0F/256,7.0F/256,f.assets.font,0xffffff});x+=10.8F;}
   }
  }
  for(const auto&q:quads){
   const auto&t=f.assets.textures.at(q.texture);
   for(int y=std::max(0,int(q.y));y<std::min(480,int(std::ceil(q.y+q.h)));++y)
    for(int x=std::max(0,int(q.x));x<std::min(640,int(std::ceil(q.x+q.w)));++x){
     auto tx=std::clamp(int((q.u+(x-q.x)/q.w*q.uw)*256),0,255);
     auto ty=std::clamp(int((q.v+(y-q.y)/q.h*q.vh)*256),0,255);
     auto src=(ty*256+tx)*4;if(t.rgba[src+3]<128)continue;
     for(int c=0;c<3;++c)pixels[(y*640+x)*3+c]=static_cast<unsigned char>(t.rgba[src+c]*((q.tint>>(8*c))&255)/255);
    }
  }
  std::ofstream out(output/name,std::ios::binary);out<<"P6\n640 480\n255\n";
  out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
 };
 image("menu.ppm");f.BeginStory(0);image("story-first.ppm");
 f.BeginStory(static_cast<unsigned>(f.assets.story.size())-1U);image("story-last.ppm");  // interlude maps carry their own page count
 f.screen=hpvr::quest::FrontScreen::Pause;f.selection=3;image("book.ppm");
 f.screen=hpvr::quest::FrontScreen::Cards;f.selection=0;image("cards.ppm");
 f.card_page=6;image("secret-card.ppm");
 f.screen=hpvr::quest::FrontScreen::Report;image("report.ppm");
 f.screen=hpvr::quest::FrontScreen::Objective;image("objective.ppm");
 image("hud.ppm",true);
 if(map_id==hpvr::quest::kHogwartsReturnMapId)for(unsigned hits=0;hits<=4;++hits)
  image("peeves-health-"+std::to_string(hits)+".ppm",true,static_cast<int>(hits));
 f.screen=hpvr::quest::FrontScreen::Vr;f.selection=1;image("vr-settings.ppm");
 f.progress.health=90;image("hud-damaged.ppm",true);
 f.screen=hpvr::quest::FrontScreen::Debug;f.selection=0;image("debugger.ppm");
 f.debug_pinned=true;image("debugger-pinned.ppm");
 f.ShowNotice(false);image("welcome.ppm");
 f.ShowNotice(true);image("release-end.ppm");
 f.screen=hpvr::quest::FrontScreen::Vr;f.selection=3;f.vr.relaxed_lesson=false;image("difficulty-original.ppm");
 f.vr.relaxed_lesson=true;image("difficulty-relaxed.ppm");
 f.selection=4;f.vr.first_person_cutscenes=false;image("camera-theatrical.ppm");
 f.vr.first_person_cutscenes=true;image("camera-harry.ppm");
 f.screen=hpvr::quest::FrontScreen::Controls;
 for(unsigned page=0;page<hpvr::quest::kControlsPageCount;++page){f.controls_page=page;image("controls-"+std::to_string(page)+".ppm");}
 f.screen=hpvr::quest::FrontScreen::Levels;f.selection=map_id;image("levels.ppm");
 // A locked row, a later chapter and the between-level summary.
 f.level_ui.unlocks=hpvr::quest::levels::ComputeLevelUnlocks(1U<<2,3,false);f.level_ui.page=0;f.selection=3;image("levels-locked.ppm");
 f.progress.house_points={120,95,160,140};f.progress.banked_beans=88;f.progress.challenge_stars=6;
 f.level_ui.entry={true,true,map_id,40,1,0,{100,80,150,95}};f.screen=hpvr::quest::FrontScreen::Game;
 f.ShowLevelSummary(map_id+1);image("summary.ppm");
 std::cout<<"FRONT_ASSETS=PASS pages="<<f.assets.story.size()<<" music="<<f.assets.music.size()
          <<" textures="<<f.assets.textures.size()<<" map="<<map_id<<" voices="<<f.assets.gameplay_audio.size()<<"\n";
 for(const auto&p:f.assets.story)std::cout<<p.dialogue_name<<"\n";
 return 0;
}
