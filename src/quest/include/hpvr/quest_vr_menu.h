#pragma once
// The live VR menu: its pages, how the Menu button opens it and how the controllers move in it.
// Values and saving are in quest_vr_settings.h, the look in quest_vr_panel.h.
#include "hpvr/quest_vr_settings.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
namespace hpvr::quest::vrmenu {
enum class Page : std::uint8_t { Root, Comfort, Spells, Graphics, Performance, Story, Controls };
inline constexpr unsigned kPageCount=7;
enum class Row : std::uint8_t {
    Turning, TurnSpeed, MatchSteering,
    Casting, VoiceCast, VoiceHints, LessonDifficulty,
    RenderScale, FloorReflections,
    RefreshRate, GpuBoost, Debugger,
    CutsceneCamera, Subtitles, UnlockLevels,
    SkipLevel,
    HelpBasics, HelpClassic, HelpGesture, HelpVoice, HelpBroom, HelpCharms,
    OpenComfort, OpenSpells, OpenGraphics, OpenPerformance, OpenStory, OpenControls, Recenter, Close };
enum class RowKind : std::uint8_t { Option, Number, Group, Action };
enum class House : std::uint8_t { None, Gryffindor, Hufflepuff, Ravenclaw, Slytherin };

inline constexpr std::array kRootRows{Row::OpenComfort,Row::OpenSpells,Row::OpenGraphics,Row::OpenPerformance,
    Row::OpenStory,Row::OpenControls,Row::Recenter,Row::Close};
inline constexpr std::array kComfortRows{Row::Turning,Row::TurnSpeed,Row::MatchSteering};
inline constexpr std::array kSpellRows{Row::Casting,Row::VoiceCast,Row::VoiceHints,Row::LessonDifficulty};
inline constexpr std::array kGraphicsRows{Row::RenderScale,Row::FloorReflections};
inline constexpr std::array kPerformanceRows{Row::RefreshRate,Row::GpuBoost,Row::Debugger};
inline constexpr std::array kStoryRows{Row::CutsceneCamera,Row::Subtitles,Row::UnlockLevels,Row::SkipLevel};
inline constexpr std::array kControlsRows{Row::HelpBasics,Row::HelpClassic,Row::HelpGesture,Row::HelpVoice,Row::HelpBroom,Row::HelpCharms};
inline constexpr unsigned kHelpPageCount=static_cast<unsigned>(kControlsRows.size());

constexpr std::span<const Row> Rows(Page page){
    switch(page){
    case Page::Comfort:return kComfortRows;
    case Page::Spells:return kSpellRows;
    case Page::Graphics:return kGraphicsRows;
    case Page::Performance:return kPerformanceRows;
    case Page::Story:return kStoryRows;
    case Page::Controls:return kControlsRows;
    default:return kRootRows;
    }
}
constexpr RowKind Kind(Row row){
    if(row>=Row::OpenComfort&&row<=Row::OpenControls)return RowKind::Group;
    if(row==Row::TurnSpeed||row==Row::RenderScale||row==Row::FloorReflections||row==Row::RefreshRate)return RowKind::Number;
    if(row==Row::Debugger||row==Row::SkipLevel||row>=Row::HelpBasics)return RowKind::Action;
    return RowKind::Option;
}
constexpr Page Target(Row row){ // the page a group row opens
    return static_cast<Page>(static_cast<unsigned>(row)-static_cast<unsigned>(Row::OpenComfort)+1U);
}
constexpr House PageHouse(Page page){
    switch(page){
    case Page::Comfort:return House::Hufflepuff;
    case Page::Spells:return House::Gryffindor;
    case Page::Graphics:return House::Ravenclaw;
    case Page::Performance:return House::Slytherin;
    case Page::Story:return House::Gryffindor;
    case Page::Controls:return House::Ravenclaw;
    default:return House::None;
    }
}
const char* Title(Page page);
const char* Blurb(Page page);
const char* Label(Row row);
std::string Value(Row row,const VrSettings& settings);
std::string Explain(Row row,const VrSettings& settings); // one plain sentence or two
float Fill(Row row,const VrSettings& settings,std::span<const int> refresh_rates); // 0..1 of a number row
bool Idle(Row row,const VrSettings& settings);           // has no effect with the other choices
// One step. Numbers stop at their ends unless `wrap`; choices always go round. False: nothing changed.
bool Step(Row row,VrSettings& settings,int direction,bool wrap,std::span<const int> refresh_rates);
const char* VoiceStatusText(unsigned status);

// One help page: either a control and what it does, or a sentence (empty `control`;
// a space in front: it goes on from the line above).
struct HelpLine { const char* control; const char* text; };
const char* HelpTitle(unsigned page);
std::span<const HelpLine> HelpLines(unsigned page);

// The left Menu button. Held for a second it opens or closes the VR menu, a short tap is the game's own menu
// button. The tap counts on release, when it is known that it was not a hold. With both grips held it
// opens at once, as before.
inline constexpr std::int64_t kHoldMs=1000;
struct MenuButton {
    struct Result { bool toggle=false,tap=false; };
    bool consumed=false; // this press has opened or closed the VR menu
    Result Update(bool focused,bool pressed,float left_grip,float right_grip,std::int64_t now_ms){
        Result result;
        if(!focused){down_=armed_=consumed=false;return result;} // a press that outlives a focus loss does nothing
        if(!pressed){
            result.tap=down_&&!consumed;
            down_=consumed=false;armed_=true;
            return result;
        }
        if(!armed_)return result;
        const bool first=!down_;
        if(first){down_=true;since_=now_ms;}
        if(!consumed&&((first&&left_grip>.75F&&right_grip>.75F)||now_ms-since_>=kHoldMs))result.toggle=consumed=true;
        return result;
    }
private:
    bool down_=false,armed_=false;
    std::int64_t since_=0;
};

// One sample of both controllers while a VR panel is open.
struct Input {
    std::array<float,2> left{},right{}; // sticks, x right and y up
    float left_trigger=0,right_trigger=0;
    bool a=false,b=false,x=false,y=false;
    bool has_xy=true;          // this controller has both X and Y
    bool tap=false;            // a short press of Menu: close
    std::int64_t now_ms=0;
};
struct Event {
    int move=0;                // rows down
    int step=0;                // +1 right trigger, -1 left trigger
    int group=0;               // +1 Y, -1 X
    bool confirm=false,back=false,close=false;
};
inline constexpr std::int64_t kRepeatFirstMs=350,kRepeatMs=150;
inline constexpr float kStickRow=.55F,kStickIdle=.35F,kTriggerPress=.7F,kTriggerRelease=.3F;
class Navigation {
public:
    // Whatever is held now counts only after it was let go.
    void Arm(){a_=b_=x_=y_=true;triggers_={true,true};stick_=2;}
    Event Update(const Input& in){
        Event e;
        e.close=in.tap;
        e.confirm=Edge(a_,in.a);e.back=Edge(b_,in.b);
        const bool x=Edge(x_,in.x),y=Edge(y_,in.y);
        e.group=int(y)-int(x);
        const bool left=TriggerEdge(0,in.left_trigger),right=TriggerEdge(1,in.right_trigger);
        e.step=right?1:left?-1:0;
        // Either stick, the one pushed further. Sideways changes nothing.
        const auto reach=[](const std::array<float,2>& s){return std::abs(s[0])+std::abs(s[1]);};
        const auto& stick=reach(in.right)>reach(in.left)?in.right:in.left;
        const float across=std::abs(stick[0]),along=std::abs(stick[1]);
        const int direction=along>=kStickRow&&along>=across?(stick[1]>0?-1:1):0;
        if(direction==0){
            if(stick_!=2||(across<kStickIdle&&along<kStickIdle))stick_=0;
        }else if(stick_!=2&&(direction!=stick_||in.now_ms>=next_)){
            next_=in.now_ms+(direction!=stick_?kRepeatFirstMs:kRepeatMs);
            stick_=direction;e.move=direction;
        }
        return e;
    }
private:
    static bool Edge(bool& held,bool now){const bool edge=now&&!held;held=now;return edge;}
    bool TriggerEdge(unsigned hand,float value){
        if(value<=kTriggerRelease)triggers_[hand]=false;
        else if(value>=kTriggerPress&&!triggers_[hand]){triggers_[hand]=true;return true;}
        return false;
    }
    bool a_=true,b_=true,x_=true,y_=true;
    std::array<bool,2> triggers_{true,true};
    int stick_=2;              // -1 up, 1 down, 0 idle, 2: held since before, wait for the middle
    std::int64_t next_=0;
};

// What was held when the VR menu closed stays away from the game until it is let go.
struct Carry {
    enum Control : unsigned { MoveStick, TurnStick, Trigger, Jump, Back, kControls };
    std::array<bool,kControls> held{};
    // Adds to what is carried already: that is hidden by now and does not show in `down`.
    void Hold(const std::array<bool,kControls>& down){for(unsigned i=0;i<kControls;++i)held[i]=held[i]||down[i];}
    // True: the game must not see this control yet.
    std::array<bool,kControls> Filter(const std::array<bool,kControls>& down){
        for(unsigned i=0;i<kControls;++i)held[i]=held[i]&&down[i];
        return held;
    }
};
} // namespace hpvr::quest::vrmenu
