#include "hpvr/quest_frontend.h"
#include "hpvr/quest_level_select_ui.h"
#include "hpvr/quest_performance.h"
#include "hpvr/quest_subtitles.h"
#include <cmath>
#include <cstdio>
namespace hpvr::quest {
namespace vrmenu {
const char* Title(Page page){
    constexpr std::array<const char*,kPageCount> titles{"VR MENU","COMFORT & MOVEMENT","SPELLS & VOICE","GRAPHICS","PERFORMANCE","STORY & LEVELS","CONTROLS"};
    return titles[static_cast<unsigned>(page)%kPageCount];
}
const char* Blurb(Page page){
    constexpr std::array<const char*,kPageCount> blurbs{"","Snap or smooth turning","Casting, voice, lessons","Sharpness, reflections","Refresh rate, frame times",
        "Cutscenes, subtitles, levels","How to play"};
    return blurbs[static_cast<unsigned>(page)%kPageCount];
}
const char* Label(Row row){
    switch(row){
    case Row::Turning:return "TURNING";
    case Row::TurnSpeed:return "TURN SPEED";
    case Row::MatchSteering:return "QUIDDITCH STEERING";
    case Row::Casting:return "SPELL CASTING";
    case Row::VoiceCast:return "VOICE CAST";
    case Row::VoiceHints:return "VOICE HINTS";
    case Row::LessonDifficulty:return "LESSON DIFFICULTY";
    case Row::RenderScale:return "RENDER SCALE";
    case Row::FloorReflections:return "WOOD FLOOR REFLECTIONS";
    case Row::RefreshRate:return "REFRESH RATE";
    case Row::GpuBoost:return "GPU BOOST";
    case Row::Debugger:return "PERFORMANCE DEBUGGER";
    case Row::CutsceneCamera:return "CUTSCENE CAMERA";
    case Row::Subtitles:return "SUBTITLES";
    case Row::UnlockLevels:return "UNLOCK ALL LEVELS";
    case Row::SkipLevel:return "SKIP THIS LEVEL";
    case Row::Recenter:return "RECENTER VIEW";
    case Row::Close:return "CLOSE";
    default:break;
    }
    if(Kind(row)==RowKind::Group)return Title(Target(row));
    return HelpTitle(static_cast<unsigned>(row)-static_cast<unsigned>(Row::HelpBasics));
}
std::string Value(Row row,const VrSettings& v){
    switch(row){
    case Row::Turning:return v.turning_mode==TurningMode::Smooth?"SMOOTH":"SNAP";
    case Row::TurnSpeed:return std::to_string(v.smooth_turn_speed)+" DEG/S";
    case Row::MatchSteering:return v.broom_by_look?"LOOK & STICK":"RIGHT HAND";
    case Row::Casting:return v.casting_mode==CastingMode::VisibleGesture?"VISIBLE GESTURE":v.casting_mode==CastingMode::Gesture?"GESTURE":"CLASSIC";
    case Row::VoiceCast:return v.voice_cast?"ON":"OFF";
    case Row::VoiceHints:return v.voice_hints?"ON":"OFF";
    case Row::LessonDifficulty:return v.relaxed_lesson?"RELAXED":"ORIGINAL";
    case Row::RenderScale:return std::to_string(v.render_scale)+"%";
    case Row::FloorReflections:return v.ssr?std::to_string(v.ssr)+"%":"OFF";
    case Row::RefreshRate:return v.refresh_rate?std::to_string(v.refresh_rate)+" HZ":"AUTOMATIC";
    case Row::GpuBoost:return v.gpu_boost?"ON":"OFF";
    case Row::CutsceneCamera:return v.first_person_cutscenes?"HARRY 1ST PERSON":"THEATRICAL";
    case Row::Subtitles:return std::string(subtitles::SettingLabel(v.subtitles));
    case Row::UnlockLevels:return v.unlock_levels?"ON":"OFF";
    default:return {};
    }
}
std::string Explain(Row row,const VrSettings& v){
    switch(row){
    case Row::Turning:return v.turning_mode==TurningMode::Smooth?"The right stick turns you for as long as you hold it.":
        "The right stick turns you in steps of 30 degrees. The most comfortable choice.";
    case Row::TurnSpeed:return v.turning_mode==TurningMode::Smooth?"How fast smooth turning is, in degrees per second.":
        "How fast smooth turning is. Has an effect when TURNING is set to SMOOTH.";
    case Row::Casting:return v.casting_mode==CastingMode::VisibleGesture?"Aim, hold the trigger and draw the spell's sign. The wand shows your line.":
        v.casting_mode==CastingMode::Gesture?"Aim, hold the trigger and draw the spell's sign. No line is shown.":
        "Aim, hold the right trigger and release it. The right spell is chosen for you.";
    case Row::MatchSteering:return v.broom_by_look?"The broom flies where you look, but stays level. Climb and dive with the right stick.":
        "The broom flies where your right hand points. The right stick up and down climbs and dives too.";
    case Row::VoiceCast:return "Say the spell while you hold the right trigger. Works with every way of casting.";
    case Row::VoiceHints:return v.voice_cast?"Shows the word to say above the target you aim at.":
        "Shows the word to say above the target you aim at. Needs VOICE CAST.";
    case Row::LessonDifficulty:return v.relaxed_lesson?"Spell lessons accept a rough drawing and have no time limit.":
        "Spell lessons as in 2001: 12 seconds, and a score of 50, 65, 80 and 95 percent.";
    case Row::RenderScale:return "Sharper above 100%, faster below it. 175% draws three times as many pixels.";
    case Row::FloorReflections:return "How strongly polished wood floors mirror the room. OFF is the fastest.";
    case Row::RefreshRate:return "Pictures per second. Only the rates your headset supports are offered.";
    case Row::GpuBoost:return "Asks the headset for more graphics power. The battery drains faster.";
    case Row::Debugger:return "Live frame times. The panel can stay open in the world while you play.";
    case Row::CutsceneCamera:return v.first_person_cutscenes?"See cutscenes through Harry's eyes. You can switch at any time.":
        "See cutscenes from the camera of the original game. You can switch at any time.";
    case Row::Subtitles:return v.subtitles==0?"No subtitles.":
        subtitles::SettingMode(v.subtitles)==subtitles::Mode::All?
            (subtitles::SettingAnchor(v.subtitles)==subtitles::Anchor::World?"Every spoken line. The text stays where it appeared.":"Every spoken line. The text follows your head."):
            (subtitles::SettingAnchor(v.subtitles)==subtitles::Anchor::World?"Prompts and lines without a voice. The text stays where it appeared.":"Prompts and lines without a voice. The text follows your head.");
    case Row::UnlockLevels:return "Takes the locks off every level in LEVEL SELECT of the main menu.";
    case Row::SkipLevel:return "Goes on to the next level. This one counts as finished perfectly, with every bean, star and card.";
    case Row::Recenter:return "Turns the game to where you look now. The same as clicking both sticks together.";
    case Row::Close:return "Back to the game. Holding the Menu button does the same.";
    case Row::HelpBasics:return "Walking, turning, jumping and the menus.";
    case Row::HelpClassic:return "Aim, hold and release.";
    case Row::HelpGesture:return "Draw the sign of the spell with the wand.";
    case Row::HelpVoice:return "Say the name of the spell.";
    case Row::HelpBroom:return "Flying lessons and Quidditch.";
    case Row::HelpCharms:return "Alohomora, Wingardium Leviosa and the other charms.";
    case Row::OpenComfort:return "How you turn, how fast, and how you steer the broom in Quidditch.";
    case Row::OpenSpells:return "How you cast spells, voice casting and how strict the lessons are.";
    case Row::OpenGraphics:return "How sharp the picture is, and the reflections on polished floors.";
    case Row::OpenPerformance:return "Refresh rate, graphics power and live frame times.";
    case Row::OpenStory:return "The camera of the cutscenes, subtitles, and a way past a level you are stuck on.";
    case Row::OpenControls:return "Every button, and every way to cast a spell.";
    }
    return {};
}
float Fill(Row row,const VrSettings& v,std::span<const int> rates){
    const auto part=[](int value,int low,int high){return high>low?std::clamp(float(value-low)/float(high-low),0.F,1.F):0.F;};
    switch(row){
    case Row::TurnSpeed:return part(v.smooth_turn_speed,30,180);
    case Row::RenderScale:return part(v.render_scale,50,175);
    case Row::FloorReflections:return part(v.ssr,0,100);
    case Row::RefreshRate:return rates.empty()?0.F:part(v.refresh_rate,0,*std::ranges::max_element(rates));
    default:return 0;
    }
}
bool Idle(Row row,const VrSettings& v){
    return (row==Row::TurnSpeed&&v.turning_mode!=TurningMode::Smooth)||(row==Row::VoiceHints&&!v.voice_cast);
}
bool Step(Row row,VrSettings& v,int direction,bool wrap,std::span<const int> rates){
    if(!direction)return false;
    const auto number=[&](int& value,int low,int high,int step){
        const int old=value;value+=direction*step;
        if(value<low)value=wrap?high:low;
        if(value>high)value=wrap?low:high;
        return value!=old;
    };
    switch(row){
    case Row::Turning:v.turning_mode=v.turning_mode==TurningMode::Snap?TurningMode::Smooth:TurningMode::Snap;return true;
    case Row::TurnSpeed:return number(v.smooth_turn_speed,30,180,30);
    case Row::MatchSteering:v.broom_by_look=!v.broom_by_look;return true;
    case Row::Casting:v.casting_mode=static_cast<CastingMode>((static_cast<int>(v.casting_mode)+3+direction)%3);return true;
    case Row::VoiceCast:v.voice_cast=!v.voice_cast;return true;
    case Row::VoiceHints:v.voice_hints=!v.voice_hints;return true;
    case Row::LessonDifficulty:v.relaxed_lesson=!v.relaxed_lesson;return true;
    case Row::RenderScale:return number(v.render_scale,50,175,5);
    case Row::FloorReflections:return number(v.ssr,0,100,5);
    case Row::RefreshRate:{ // the nearest offered rate on that side; the saved one may not be offered here
        if(rates.empty())return false;
        int best=-1;
        for(const int rate:rates)if(direction>0?rate>v.refresh_rate:rate<v.refresh_rate)
            if(best<0||(direction>0?rate<best:rate>best))best=rate;
        if(best<0&&wrap)best=direction>0?*std::ranges::min_element(rates):*std::ranges::max_element(rates);
        if(best<0||best==v.refresh_rate)return false;
        v.refresh_rate=best;return true;}
    case Row::GpuBoost:v.gpu_boost=!v.gpu_boost;return true;
    case Row::CutsceneCamera:v.first_person_cutscenes=!v.first_person_cutscenes;return true;
    case Row::Subtitles:v.subtitles=subtitles::NextSetting(v.subtitles,direction);return true;
    case Row::UnlockLevels:v.unlock_levels=!v.unlock_levels;return true;
    default:return false;
    }
}
const char* VoiceStatusText(unsigned status){
    constexpr std::array<const char*,8> texts{"Voice is off.","Allow the microphone to use voice casting.","Voice is loading.","Voice is ready: aim and hold the trigger.",
        "Listening for a spell.","Waiting to listen again.","Voice does not work on this device.","The microphone did not answer. Trying again."};
    return texts[std::min<std::size_t>(status,texts.size()-1)];
}
const char* HelpTitle(unsigned page){
    constexpr std::array<const char*,kHelpPageCount> titles{"BASICS","CLASSIC CASTING","GESTURE CASTING","VOICE CASTING","BROOM FLIGHT","CHARMS"};
    return titles[std::min(page,kHelpPageCount-1)];
}
namespace {
constexpr std::array kBasics{
    HelpLine{"LEFT STICK","Walk. Click it while you walk to sprint."},
    HelpLine{"RIGHT STICK","Turn. In steps or smoothly: COMFORT & MOVEMENT."},
    HelpLine{"RIGHT TRIGGER","Cast a spell; confirm in the game's menus."},
    HelpLine{"A","Jump."},
    HelpLine{"B OR MENU","Pause, or one step back in a menu."},
    HelpLine{"HOLD MENU","Opens and closes this VR menu."},
#if defined(HPVR_PCVR)
    HelpLine{"BOTH GRIPS + B","The VR menu too, if SteamVR keeps Menu for itself."},
#else
    HelpLine{"BOTH GRIPS + MENU","Opens and closes the VR menu at once."},
#endif
    HelpLine{"BOTH STICKS","Click them together to recenter the view."}};
constexpr std::array kClassic{
    HelpLine{"","Choose CLASSIC under SPELLS & VOICE."},
    HelpLine{"","Hold the right trigger to aim."},
    HelpLine{"","Point at the spell symbol of an object. It lights up."},
    HelpLine{"","Release the trigger to cast."},
    HelpLine{"","The right spell is chosen for you, and no gesture is needed."},
    HelpLine{"","Spell lessons still ask you to draw."}};
constexpr std::array kGesture{
    HelpLine{"","Choose VISIBLE GESTURE or GESTURE under SPELLS & VOICE."},
    HelpLine{"","Hold the right trigger."},
    HelpLine{"","Aim at a spell symbol to lock on to it."},
    HelpLine{"","Draw the sign of the spell, then release."},
    HelpLine{"","VISIBLE GESTURE shows the line you draw, GESTURE does not."},
    HelpLine{"","In the game the sign may be turned to any side."},
    HelpLine{"","In lessons, follow the pattern you are shown."}};
constexpr std::array kVoice{
    HelpLine{"","Turn on VOICE CAST under SPELLS & VOICE."},
    HelpLine{"","Hold the right trigger and aim at a spell symbol."},
    HelpLine{"","Say its spell: Flipendo, Alohomora, Wingardium Leviosa,"},
    HelpLine{""," Incendio or Lumos."},
    HelpLine{"","Keep holding, pause and say it again to cast again."},
    HelpLine{"","Voice casting is experimental and only tested by the author."},
    HelpLine{"","It may not understand every voice or accent."}};
constexpr std::array kBroom{
    HelpLine{"LEFT STICK","Fly forward, back and sideways. Let go to brake."},
    HelpLine{"RIGHT STICK","Left and right: turn. Up and down: climb and dive."},
    HelpLine{"HOOPS","Fly through the bright hoops in their order."},
    HelpLine{"","In a Quidditch match:"},
    HelpLine{"RIGHT HAND","Point it where you want to fly, or see COMFORT & MOVEMENT."},
    HelpLine{"TRIGGER, B","Right trigger: faster. B: brake."},
    HelpLine{"RIGHT GRIP","Close your hand on the Snitch to catch it."}};
constexpr std::array kCharms{
    HelpLine{"","Finish the lesson to learn a charm."},
    HelpLine{"","Hold the right trigger and aim at the symbol."},
    HelpLine{"","Locks need Alohomora, blocks need Wingardium Leviosa."},
    HelpLine{"","CLASSIC: release to cast. GESTURE: draw the sign, then release."},
    HelpLine{"","A block is up? Hold the right trigger again"},
    HelpLine{""," and move the wand to carry it to a plate."},
    HelpLine{"","Release to drop it. Voice casting knows the charms too."}};
} // namespace
std::span<const HelpLine> HelpLines(unsigned page){
    switch(page){
    case 0:return kBasics;
    case 1:return kClassic;
    case 2:return kGesture;
    case 3:return kVoice;
    case 4:return kBroom;
    default:return kCharms;
    }
}
} // namespace vrmenu

void QuestFrontEnd::ToggleVrMenu(){
    if(VrPanel()){screen=vr_return;selection=vr_return_selection;}
    else{
        skip_armed=false;debug_pinned=false;vr_return=screen;vr_return_selection=selection;
        // Always the first page, on the group used last.
        screen=FrontScreen::Vr;vr_page=vrmenu::Page::Root;selection=vr_rows[0]<vrmenu::kPageCount-1?vr_rows[0]:0;
        vr_navigation.Arm();
    }
    confirm_down_=back_down_=stick_down_=horizontal_down_=true;
}
void QuestFrontEnd::OpenVrPage(vrmenu::Page target){
    skip_armed=false;
    if(screen==FrontScreen::Vr)vr_rows[static_cast<unsigned>(vr_page)]=selection;
    screen=FrontScreen::Vr;vr_page=target;
    if(target!=vrmenu::Page::Root)vr_rows[0]=static_cast<unsigned>(target)-1U;
    selection=std::min(vr_rows[static_cast<unsigned>(target)],static_cast<unsigned>(vrmenu::Rows(target).size())-1U);
}
// The level SKIP THIS LEVEL goes to; 0: nothing to skip here.
unsigned QuestFrontEnd::SkipTarget()const{
    if((vr_return!=FrontScreen::Game&&vr_return!=FrontScreen::Pause)||slot>=3||progress.phase<1)return 0;
    return levels::NextReachableMap(progress.map_id);
}
FrontAction QuestFrontEnd::VrInput(const vrmenu::Input& input){
    using vrmenu::Page;using vrmenu::Row;using vrmenu::RowKind;
    const auto event=vr_navigation.Update(input);
    if(event.close){ToggleVrMenu();return FrontAction::Resume;}
    const auto go=[&](int by){ // the group before or after this one
        const int groups=static_cast<int>(vrmenu::kPageCount)-1;
        const int now=vr_page==Page::Root?(by>0?groups-1:0):static_cast<int>(vr_page)-1;
        OpenVrPage(static_cast<Page>((now+groups+by)%groups+1));
    };
    if(screen==FrontScreen::Debug){
        if((event.confirm||event.step>0)&&vr_return==FrontScreen::Game){
            debug_pinned=true;screen=FrontScreen::Game;selection=vr_return_selection;
            confirm_down_=back_down_=stick_down_=horizontal_down_=true;return FrontAction::Resume;
        }
        if(event.back)OpenVrPage(Page::Performance);
        else if(event.group)go(event.group);
        return FrontAction::None;
    }
    if(screen==FrontScreen::Controls){
        if(event.back){vr_rows[static_cast<unsigned>(Page::Controls)]=controls_page;OpenVrPage(Page::Controls);}
        else if(event.group)go(event.group);
        else if(const int turn=event.confirm?1:event.step?event.step:event.move)
            controls_page=(controls_page+vrmenu::kHelpPageCount+static_cast<unsigned>(turn+int(vrmenu::kHelpPageCount)))%vrmenu::kHelpPageCount;
        return FrontAction::None;
    }
    const auto rows=vrmenu::Rows(vr_page);const auto count=static_cast<unsigned>(rows.size());
    selection=std::min(selection,count-1);
    if(event.back){
        if(vr_page!=Page::Root){OpenVrPage(Page::Root);return FrontAction::None;}
        ToggleVrMenu();return FrontAction::Resume;
    }
    if(event.group){go(event.group);return FrontAction::None;}
    if(event.move){
        selection=(selection+count+static_cast<unsigned>(event.move+int(count)))%count;
        vr_rows[static_cast<unsigned>(vr_page)]=selection;skip_armed=false;
    }
    const Row row=rows[selection];
    const auto kind=vrmenu::Kind(row);
    if(kind==RowKind::Group||kind==RowKind::Action){
        if(!event.confirm&&event.step<=0)return FrontAction::None;
        if(kind==RowKind::Group){OpenVrPage(vrmenu::Target(row));return FrontAction::None;}
        if(row==Row::Close){ToggleVrMenu();return FrontAction::Resume;}
        if(row==Row::Recenter)return FrontAction::RecenterView;
        if(row==Row::SkipLevel){ // the second press skips
            if(!SkipTarget())return FrontAction::None;
            if(!std::exchange(skip_armed,!skip_armed))return FrontAction::None;
            ToggleVrMenu();return FrontAction::SkipLevel;
        }
        vr_rows[static_cast<unsigned>(vr_page)]=selection;
        if(row==Row::Debugger){debug_pinned=false;screen=FrontScreen::Debug;}
        else{screen=FrontScreen::Controls;controls_page=static_cast<unsigned>(row)-static_cast<unsigned>(Row::HelpBasics);}
        selection=0;return FrontAction::None;
    }
    if(event.confirm?vrmenu::Step(row,vr,1,true,refresh_rates):vrmenu::Step(row,vr,event.step,false,refresh_rates))
    {
        vr_save_failed=!WriteVrSettings(saves.parent_path(),vr);
        if(row==Row::UnlockLevels)levels::RefreshLevelUnlocks(*this);
    }
    return FrontAction::None;
}
vrpanel::View QuestFrontEnd::VrView()const{
    using vrmenu::Page;using vrmenu::Row;using vrmenu::RowKind;
    using Layout=vrpanel::View::Layout;
    vrpanel::View view;
    const bool pinned=screen==FrontScreen::Game;
    if(screen==FrontScreen::Debug||pinned){
        view.layout=Layout::Debugger;view.title="PERFORMANCE DEBUGGER";view.crumb="VR MENU  /  PERFORMANCE";
        view.house=vrmenu::PageHouse(Page::Performance);
        const auto& p=performance;
        const auto text=[](float n,const char* unit){
            if(!std::isfinite(n)||n<0)return std::string("-");
            char b[40];std::snprintf(b,sizeof(b),"%.1f%s",double(n),unit);return std::string(b);
        };
        view.big[0]=text(p.fps,"");view.big_label[0]="FRAMES PER SECOND";
        view.big[1]=text(p.frame_ms,"");view.big_label[1]="MS PER FRAME";
        view.counters={{"HEADSET LOAD",text(p.cpu_util," %"),text(p.gpu_util," %")},
            {"APP, FROM THE HEADSET",text(p.app_cpu_ms," MS"),text(p.app_gpu_ms," MS")},
            {"WORK PER FRAME",text(p.cpu_ms," MS"),text(p.gpu_ms," MS")},
            {"LEFT EYE",text(p.cpu_eye[0]," MS"),text(p.gpu_eye[0]," MS")},
            {"RIGHT EYE",text(p.cpu_eye[1]," MS"),text(p.gpu_eye[1]," MS")},
            {"FLOOR REFLECTION COPY","",text(p.copy_ms," MS")}};
        view.picture=std::to_string(p.width)+" x "+std::to_string(p.height)+" per eye at "+std::to_string(p.scale)+"%";
        view.detail="Eyes: the CPU records the drawing, the GPU does it. A dash means: not available.";
        if(pinned)view.hints={{"HOLD MENU","VR menu"}};
        else{
            if(vr_return==FrontScreen::Game)view.hints.push_back({"TRIGGER","Keep open and play"});
            view.hints.push_back({"B","Back"});view.hints.push_back({"MENU","Close"});
        }
        return view;
    }
    if(screen==FrontScreen::Controls){
        const unsigned help=std::min(controls_page,vrmenu::kHelpPageCount-1);
        view.layout=Layout::Help;view.title=vrmenu::HelpTitle(help);view.house=vrmenu::PageHouse(Page::Controls);
        view.crumb="VR MENU  /  CONTROLS  /  PAGE "+std::to_string(help+1)+" OF "+std::to_string(vrmenu::kHelpPageCount);
        for(const auto& line:vrmenu::HelpLines(help))view.help.emplace_back(line.control,line.text);
        view.hints={{"TRIGGERS","Next, previous page"},{"B","Back"},{"MENU","Close"}};
        return view;
    }
    const auto rows=vrmenu::Rows(vr_page);
    const auto total=static_cast<unsigned>(rows.size()),chosen=std::min(selection,total-1);
    view.title=vrmenu::Title(vr_page);view.house=vrmenu::PageHouse(vr_page);
    view.crumb=vr_page==Page::Root?"HARRY POTTER VR":"VR MENU";
    view.total=total;view.first=vrpanel::FirstVisible(chosen,total);
    for(unsigned i=view.first;i<std::min(total,view.first+vrpanel::kVisibleRows);++i){
        const Row row=rows[i];vrpanel::ViewRow line;
        line.kind=vrmenu::Kind(row);line.label=vrmenu::Label(row);line.selected=i==chosen;
        line.serif=vr_page==Page::Root;
        if(line.kind==RowKind::Group){line.house=vrmenu::PageHouse(vrmenu::Target(row));line.value=vrmenu::Blurb(vrmenu::Target(row));}
        else line.value=vrmenu::Value(row,vr);
        line.idle=vrmenu::Idle(row,vr)||(row==Row::SkipLevel&&!SkipTarget());
        if(row==Row::SkipLevel&&skip_armed)line.value="PRESS AGAIN";
        if(line.kind==RowKind::Number){
            auto less=vr,more=vr;
            line.fill=vrmenu::Fill(row,vr,refresh_rates);
            line.less=vrmenu::Step(row,less,-1,false,refresh_rates);line.more=vrmenu::Step(row,more,1,false,refresh_rates);
        }
        view.rows.push_back(std::move(line));
    }
    const Row row=rows[chosen];const auto kind=vrmenu::Kind(row);
    view.detail=vrmenu::Explain(row,vr);
    if(row==Row::SkipLevel){
        if(const auto* next=FindQuestMap(SkipTarget());next&&next->id)view.extra=(skip_armed?"Press again to go to ":"Next: ")+std::string(next->menu_title)+".";
        else view.extra=vr_return==FrontScreen::Game||vr_return==FrontScreen::Pause?"There is no level after this one.":"Start or continue a game first.";
    }
    if(vr_save_failed){view.extra="The settings could not be saved. They last until the next level loads.";view.warning=true;}
    else if(vr.voice_cast&&(row==Row::VoiceCast||row==Row::VoiceHints))view.extra=vrmenu::VoiceStatusText(voice_status);
    view.hints.push_back({"STICK","Choose"});
    if(kind==RowKind::Group)view.hints.push_back({"A","Open"});
    else if(kind==RowKind::Action)view.hints.push_back({"A",row==Row::Close?"Close":row==Row::Recenter?"Recenter":row==Row::SkipLevel?"Skip":"Open"});
    else view.hints.push_back({"TRIGGERS","Change"});
    if(vr_has_xy)view.hints.push_back({"X Y","Page"});
    view.hints.push_back({"B",vr_page==Page::Root?"Close":"Back"});
    view.hints.push_back({"MENU","Close"});
    if(vr_page==Page::Root)view.hints.erase(view.hints.end()-2);
    return view;
}
} // namespace hpvr::quest
