#include "../tests/vr_menu_test_steps.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
void Check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
}
int main(){try{
    const auto dir=std::filesystem::temp_directory_path()/("hpvr-c36-ui-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir/"SaveGames");
    {std::ofstream f(dir/"vr-settings.1");f<<"HPVR_VR1 175 40 1 "<<VrSettingsChecksum(175,40,1)<<'\n';}
    auto settings=ReadVrSettings(dir);
    Check(settings.render_scale==175&&settings.ssr==40&&settings.first_person_cutscenes,"VR1 keeps rendering, missing camera uses current default");
    settings.relaxed_lesson=true;settings.welcome_seen=true;
    {std::ofstream f(dir/"vr-settings.0");f<<"HPVR_VR2 175 40 2 1 1 "<<VrSettingsChecksumV2(settings,2)<<'\n';}
    settings=ReadVrSettings(dir);
    Check(settings.generation==2&&settings.relaxed_lesson&&settings.welcome_seen&&settings.first_person_cutscenes,"VR2 preserves difficulty and welcome, missing camera uses current default");
    settings.first_person_cutscenes=true;
    Check(WriteVrSettings(dir,settings),"VR3 durable write");
    auto loaded=ReadVrSettings(dir);
    Check(loaded.generation==3&&loaded.first_person_cutscenes&&loaded.relaxed_lesson&&loaded.welcome_seen&&loaded.render_scale==175&&loaded.ssr==40,"VR3 round trip all preferences");
    Check(VrSettingsChecksumV2(loaded,loaded.generation)!=VrSettingsChecksumV3(loaded,loaded.generation),"camera participates in checksum");
    {std::ofstream f(dir/"vr-settings.1");f<<"HPVR_VR3 175 40 3 1 1 2 "<<VrSettingsChecksumV3(settings,3)<<'\n';}
    loaded=ReadVrSettings(dir);Check(loaded.generation==2&&loaded.first_person_cutscenes,"malformed camera flag falls back to VR2 and current camera default");
    {std::ofstream f(dir/"vr-settings.1");f<<"HPVR_VR3 175 40 3 1 1 1 0\n";}
    Check(ReadVrSettings(dir).generation==2,"corrupt camera bank retains prior preferences");

    loaded.first_person_cutscenes=false; // Exercise live theatre-to-Harry toggling independent of defaults.
    QuestFrontEnd front;front.saves=dir/"SaveGames";front.vr=loaded;front.BeginGame();front.ToggleVrMenu();
    Check(!front.PausesWorld()&&!front.PausesAudio()&&front.WorldVisible(),"VR menu keeps cutscene simulation and audio live");
    vrmenu_test::SelectRow(front,vrmenu::Row::CutsceneCamera);
    Check(front.VrInput({.right_trigger=1,.a=true})==FrontAction::None&&!front.vr.first_person_cutscenes,"opening press cannot immediately toggle camera");
    vrmenu_test::Next(front);
    Check(front.screen==FrontScreen::Vr&&front.vr.first_person_cutscenes&&front.VrView().rows[front.selection].value=="HARRY 1ST PERSON","trigger changes camera live without closing panel");
    Check(ReadVrSettings(dir).first_person_cutscenes,"camera choice saves immediately");
    front.VrInput({.right_trigger=1});Check(front.vr.first_person_cutscenes,"held trigger cannot oscillate mode");
    vrmenu_test::Previous(front);
    Check(!front.vr.first_person_cutscenes&&!ReadVrSettings(dir).first_person_cutscenes,"left trigger toggles and saves camera");
    vrmenu_test::SelectRow(front,vrmenu::Row::Close);
    Check(vrmenu_test::A(front)==FrontAction::Resume&&!front.Visible(),"CLOSE returns to ongoing game");
    std::filesystem::remove_all(dir);
    std::cout<<"C36_FRONTEND=PASS settings=LEGACY_COMPATIBLE camera=LIVE_PERSISTED\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"C36_FRONTEND_FAIL="<<e.what()<<'\n';return 1;}}
