#include "hpvr/quest_frontend.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace hpvr::quest;
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
struct Temporary {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("hpvr-c44-settings-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temporary(){Check(std::filesystem::create_directory(path),"isolated settings test directory");}
    ~Temporary(){std::error_code ignored;std::filesystem::remove_all(path,ignored);}
};
std::uint32_t Checksum(const std::string& fields){
    std::uint32_t hash=2166136261U;
    for(unsigned char value:fields)hash=(hash^value)*16777619U;
    return hash;
}
void Fixture(const std::filesystem::path& root,int bank,const std::string& line){
    std::filesystem::create_directories(root);
    std::ofstream file(root/("vr-settings."+std::to_string(bank)),std::ios::trunc);
    file<<line<<'\n';file.close();Check(!file.fail(),"write synthetic settings fixture");
}
std::string Record(const char* magic,const std::string& fields){
    std::string spaced=fields;
    std::replace(spaced.begin(),spaced.end(),':',' ');
    return std::string(magic)+" "+spaced+" "+std::to_string(Checksum(fields));
}
std::string TextAt(const QuestFrontEnd& front,float y,float minimum_x=0){
    std::string result;
    for(const auto& quad:front.Quads())if(quad.texture==front.assets.font&&std::abs(quad.y-y)<.01F&&quad.x>=minimum_x){
        const auto column=static_cast<unsigned>(std::lround(quad.u*256-2))/16;
        const auto row=static_cast<unsigned>(std::lround(quad.v*256-2))/16;
        result+=static_cast<char>(row*16+column);
    }
    return result;
}
}

int main(){try{
    using namespace hpvr::quest;
    Temporary temporary;
    const auto untouched=temporary.path/"untouched";
    const auto defaults=ReadVrSettings(untouched);
    Check(defaults.casting_mode==CastingMode::Classic&&!defaults.voice_cast&&!defaults.voice_hints,"classic, voice-off and hidden-hint defaults");
    Check(defaults.render_scale==100&&defaults.ssr==30&&defaults.relaxed_lesson&&defaults.first_person_cutscenes&&
          !defaults.welcome_seen&&defaults.refresh_rate==90,"existing defaults preserved");
    Check(!std::filesystem::exists(untouched),"reading absent settings does not create files");
    Check(defaults.turning_mode==TurningMode::Snap&&defaults.smooth_turn_speed==90,"turning preserves snap by default");
    Check(defaults.gpu_boost,"GPU boost defaults on");
    for(bool enabled:{false,true}){
        auto boost=defaults;boost.gpu_boost=enabled;
        Check(WriteVrSettings(temporary.path/"boost",boost)&&ReadVrSettings(temporary.path/"boost").gpu_boost==enabled,"GPU boost choice round-trips");
    }
    Check(!UsesGestureCasting(CastingMode::Classic)&&!ShowsGestureTrace(CastingMode::Classic),"classic gesture policy");
    Check(UsesGestureCasting(CastingMode::VisibleGesture)&&ShowsGestureTrace(CastingMode::VisibleGesture),"visible gesture policy");
    Check(UsesGestureCasting(CastingMode::Gesture)&&!ShowsGestureTrace(CastingMode::Gesture),"unassisted gesture policy");

    for(int legacy=0;legacy<2;++legacy){
        const auto root=temporary.path/("legacy4-"+std::to_string(legacy));
        const auto fields="145:55:12:0:1:0:"+std::to_string(legacy)+":120";
        Fixture(root,0,Record("HPVR_VR4",fields));
        auto migrated=ReadVrSettings(root);
        Check(migrated.generation==12&&migrated.casting_mode==(legacy?CastingMode::Gesture:CastingMode::Classic)&&
              !migrated.voice_cast&&!migrated.voice_hints,"VR4 manual flag migrates with voice and hints off");
        Check(migrated.render_scale==145&&migrated.ssr==55&&!migrated.relaxed_lesson&&migrated.welcome_seen&&
              !migrated.first_person_cutscenes&&migrated.refresh_rate==120,"VR4 unrelated choices preserved");
        Check(WriteVrSettings(root,migrated)&&migrated.generation==13,"migrated settings write new generation");
        std::ifstream saved(root/"vr-settings.1");std::string magic;saved>>magic;
        Check(magic=="HPVR_VR11","migrated save upgrades to VR11");
        Check(ReadVrSettings(root).casting_mode==migrated.casting_mode,"migration survives second read");
    }
    for(int version=1;version<=3;++version){
        const auto root=temporary.path/("legacy"+std::to_string(version));
        std::string fields="125:50:8";
        if(version>=2)fields+=":0:1";
        if(version>=3)fields+=":0";
        Fixture(root,0,Record(("HPVR_VR"+std::to_string(version)).c_str(),fields));
        auto migrated=ReadVrSettings(root);
        Check(migrated.generation==8&&migrated.casting_mode==CastingMode::Classic&&!migrated.voice_cast&&!migrated.voice_hints&&
              migrated.refresh_rate==90,"older schemas retain default new controls");
        Check(migrated.relaxed_lesson==(version==1)&&migrated.welcome_seen==(version>=2)&&
              migrated.first_person_cutscenes==(version<3),"older schema choices migrate unchanged");
    }
    for(int mode=0;mode<3;++mode)for(bool voice:{false,true}){
        const auto root=temporary.path/("legacy5-"+std::to_string(mode)+(voice?"-voice":"-silent"));
        const auto fields="155:65:20:0:1:0:"+std::to_string(mode)+":72:"+(voice?"1":"0");
        Fixture(root,0,Record("HPVR_VR5",fields));
        auto migrated=ReadVrSettings(root);
        Check(migrated.generation==20&&migrated.casting_mode==static_cast<CastingMode>(mode)&&
              migrated.voice_cast==voice&&!migrated.voice_hints,"VR5 voice choice survives with hints hidden");
        Check(migrated.render_scale==155&&migrated.ssr==65&&!migrated.relaxed_lesson&&migrated.welcome_seen&&
              !migrated.first_person_cutscenes&&migrated.refresh_rate==72,"VR5 migration preserves unrelated choices");
        Check(WriteVrSettings(root,migrated),"VR5 settings upgrade to VR7");
        const auto read=ReadVrSettings(root);
        Check(read.generation==21&&read.voice_cast==voice&&!read.voice_hints&&read.casting_mode==migrated.casting_mode,
              "VR5 migrated preferences survive reload");
    }

    for(int version=1;version<=6;++version){
        const auto root=temporary.path/("turn-migration-"+std::to_string(version));
        std::string fields="145:55:42";
        if(version>=2)fields+=":0:1";
        if(version>=3)fields+=":0";
        if(version==4)fields+=":1:120";
        if(version>=5)fields+=":2:120:1";
        if(version>=6)fields+=":1";
        Fixture(root,0,Record(("HPVR_VR"+std::to_string(version)).c_str(),fields));
        auto migrated=ReadVrSettings(root);
        Check(migrated.generation==42&&migrated.turning_mode==TurningMode::Snap&&migrated.smooth_turn_speed==90,
              "all legacy schemas default to snap and preserve their generation");
        Check(migrated.render_scale==145&&migrated.ssr==55&&migrated.voice_cast==(version>=5)&&
              migrated.voice_hints==(version>=6),"turn migration does not reset established quality or voice preferences");
        Check(WriteVrSettings(root,migrated)&&ReadVrSettings(root).generation==43,"legacy turning migration round-trips");
    }
    const auto turn_round_trip=temporary.path/"turn-round-trip";
    {
        const auto root=temporary.path/"boost-migration";
        Fixture(root,0,Record("HPVR_VR7","145:55:42:0:1:0:2:120:1:1:1:60"));
        auto v=ReadVrSettings(root);
        Check(v.generation==42&&v.gpu_boost&&v.turning_mode==TurningMode::Smooth&&v.smooth_turn_speed==60&&v.voice_cast,"VR7 enables boost without resetting established preferences");
        v.gpu_boost=false;Check(WriteVrSettings(root,v)&&!ReadVrSettings(root).gpu_boost,"migrated boost can be persistently disabled");
    }
    VrSettings turning;turning.voice_cast=true;turning.voice_hints=true;turning.casting_mode=CastingMode::VisibleGesture;
    for(auto mode:{TurningMode::Snap,TurningMode::Smooth})for(int speed=30;speed<=180;speed+=30){
        turning.turning_mode=mode;turning.smooth_turn_speed=speed;
        Check(WriteVrSettings(turn_round_trip,turning),"save every turning choice");
        const auto read=ReadVrSettings(turn_round_trip);
        Check(read.turning_mode==mode&&read.smooth_turn_speed==speed&&read.voice_cast&&read.voice_hints&&
              read.casting_mode==CastingMode::VisibleGesture,"turn choice persists independently of spell controls");
    }
    const auto turn_generation=turning.generation;
    for(int speed:{-30,0,29,31,181,1000000}){
        turning.smooth_turn_speed=speed;
        Check(!WriteVrSettings(turn_round_trip,turning)&&turning.generation==turn_generation,"invalid turn speed cannot overwrite settings");
    }
    turning.smooth_turn_speed=90;turning.turning_mode=static_cast<TurningMode>(2);
    Check(!WriteVrSettings(turn_round_trip,turning)&&turning.generation==turn_generation,"invalid turning enum cannot overwrite settings");

    const auto round_trip=temporary.path/"round-trip";
    VrSettings saved;saved.render_scale=175;saved.ssr=45;saved.relaxed_lesson=false;saved.first_person_cutscenes=false;
    saved.welcome_seen=true;saved.refresh_rate=80;
    for(int mode=0;mode<3;++mode)for(bool voice:{false,true})for(bool hints:{false,true}){
        saved.casting_mode=static_cast<CastingMode>(mode);saved.voice_cast=voice;saved.voice_hints=hints;
        Check(WriteVrSettings(round_trip,saved),"save each mode and independent voice and hint choices");
        const auto read=ReadVrSettings(round_trip);
        Check(read.casting_mode==saved.casting_mode&&read.voice_cast==voice&&read.voice_hints==hints&&
              read.generation==saved.generation,"twelve casting combinations round-trip");
        Check(read.render_scale==175&&read.ssr==45&&!read.relaxed_lesson&&!read.first_person_cutscenes&&
              read.welcome_seen&&read.refresh_rate==80,"saving casting leaves other settings unchanged");
    }
    const auto generation=saved.generation;
    saved.casting_mode=static_cast<CastingMode>(3);
    Check(!WriteVrSettings(round_trip,saved)&&saved.generation==generation,"invalid enum rejected without write");
    Check(ReadVrSettings(round_trip).casting_mode==CastingMode::Gesture,"invalid write preserves previous bank");

    const auto invalid=temporary.path/"invalid";
    const auto good=Record("HPVR_VR5","100:30:4:1:0:1:1:90:1");
    Fixture(invalid,0,good);
    for(const auto& bad:{Record("HPVR_VR5","100:30:5:1:0:1:3:90:1"),
                         Record("HPVR_VR5","100:30:5:1:0:1:-1:90:1"),
                         Record("HPVR_VR5","100:30:5:1:0:1:2:90:2"),
                         Record("HPVR_VR5","100:30:5:1:0:1:2:75:0"),
                         Record("HPVR_VR5","100:30:5:1:0:1:2:90:0")+" extra",
                         std::string("HPVR_VR5 100 30 5 1 0 1 2 90"),
                         std::string("HPVR_VR5 100 30 5 1 0 1 2 90 0 0"),
                         Record("HPVR_VR6","100:30:5:1:0:1:2:90:0"),
                         Record("HPVR_VR6","100:30:5:1:0:1:2:90:0:2"),
                         Record("HPVR_VR6","100:30:5:1:0:1:2:90:0:-1"),
                         Record("HPVR_VR6","100:30:5:1:0:1:2:90:0:1")+" extra",
                         std::string("HPVR_VR6 100 30 5 1 0 1 2 90 0 1 0"),
                         Record("HPVR_VR7","100:30:5:1:0:1:2:90:0:1"),
                         Record("HPVR_VR7","100:30:5:1:0:1:2:90:0:1:2:90"),
                         Record("HPVR_VR7","100:30:5:1:0:1:2:90:0:1:1:0"),
                         Record("HPVR_VR7","100:30:5:1:0:1:2:90:0:1:1:95"),
                         Record("HPVR_VR7","100:30:5:1:0:1:2:90:0:1:1:180")+" extra",
                         Record("HPVR_VR8","100:30:5:1:0:1:2:90:0:1:1:90")}){
        Fixture(invalid,1,bad);
        const auto read=ReadVrSettings(invalid);
        Check(read.generation==4&&read.casting_mode==CastingMode::VisibleGesture&&read.voice_cast&&!read.voice_hints,
              "invalid newer bank falls back to valid mode, voice and migrated hidden hints");
    }
    Fixture(invalid,0,Record("HPVR_VR6","100:30:6:1:0:1:1:90:1:1"));
    Fixture(invalid,1,"HPVR_VR6 100 30 7 1 0 1 2 90 0 0 0");
    auto fallback=ReadVrSettings(invalid);
    Check(fallback.generation==6&&fallback.voice_hints&&fallback.voice_cast&&
          fallback.casting_mode==CastingMode::VisibleGesture,"corrupt newer VR6 bank preserves explicitly enabled hints");
    Fixture(invalid,1,Record("HPVR_VR5","100:30:7:1:0:1:2:120:1"));
    fallback=ReadVrSettings(invalid);
    Check(fallback.generation==7&&!fallback.voice_hints&&fallback.voice_cast&&
          fallback.casting_mode==CastingMode::Gesture&&fallback.refresh_rate==120,
          "newer VR5 bank cannot inherit hints from an older VR6 bank");

    // The rows of the VR menu: quest_vr_menu_tests.
    QuestFrontEnd front;front.assets.font=123;front.assets.white=124;front.ShowNotice(false);
    Check(TextAt(front,78)=="VERSION0.9.2-WELCOME"&&TextAt(front,122)=="THEWHOLESTORYISHERE:ALL30LEVELS."&&
          TextAt(front,194)=="ITHASONLYBEENTESTEDBYTHEAUTHOR.","welcome states the version and author-only voice testing");
    for(unsigned map:{0U,1U,2U,3U})for(auto screen:{FrontScreen::Welcome,FrontScreen::ReleaseEnd})for(unsigned row:{0U,1U}){
        front.assets.map_id=map;front.screen=screen;front.selection=row;
        for(const auto& quad:front.Quads())Check(quad.x>=0&&quad.y>=0&&quad.x+quad.w<=640&&quad.y+quad.h<=480,
                                              "notice text and both actions fit on both maps");
    }
    front.assets.map_id=2;front.screen=FrontScreen::ReleaseEnd;
    Check(TextAt(front,78)=="BROOMSTICKTRAININGCOMPLETE","flying completion is not labeled as Flipendo");
    // The invented HOOPS/TIME/STAGE text row became BroomHud's HoopTimer and countdown bars
    // (LevelHudBakes, quest_frontend_tests).
    std::cout<<"C44_SETTINGS_TESTS=PASS\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
