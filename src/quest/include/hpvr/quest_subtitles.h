#pragma once
// VR subtitle / prompt overlay: the text pipeline.
//
// Retail HP1 prints DeliverDialog lines as subtitles (hpdialog.int, or the raw
// text when Localize misses), except emote ids (Narrator.DeliverDialog skips any
// id whose caps() contains "EMOTIV": grunts, gasps, "EMOTIVE - grunt 3"
// placeholders) and only while baseHUD.bDrawDialogText is on (exec ToggleDialog;
// the VR SUBTITLES setting stands in for it). It shows gameplay prompts from pickup.int
// (ingame_help_NN, hit_malfoy_text, flying_key_text_NN).
//
// Everything here is portable: owned strings are read from the player's
// installation (system/hpdialog.int and system/pickup.int; other languages use
// their own extension), and the layout is produced as FrontQuads in the
// 640x480 menu frame, using the front-end 5x7 font atlas. The Android scene
// (quest_scene.cpp) uploads those quads and draws them head- or world-locked.
#include "hpvr/quest_dialogue.h"
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_frontend_flow.h"
#include "hpvr/quest_hogfront2.h"  // dialogue::LiteralLine, CueKey

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::subtitles {
// VrSettings::subtitles packs what is shown and where. 0 is off; TEXT shows
// lines that have no voice (literal cutscene text and gameplay prompts), ALL
// also captions voiced dialogue. Default ALL/HEAD: retail draws every spoken
// line (baseHud.bDrawDialogText defaults to True); a saved choice is kept.
enum class Mode : std::uint8_t { Off=0, Text=1, All=2 };
enum class Anchor : std::uint8_t { Head=0, World=1 };
inline constexpr int kSettingCount=5;  // OFF, TEXT/HEAD, TEXT/WORLD, ALL/HEAD, ALL/WORLD
inline constexpr int kDefaultSetting=3;
constexpr bool ValidSetting(int value){return value>=0&&value<kSettingCount;}
constexpr Mode SettingMode(int value){return value<=0||value>=kSettingCount?Mode::Off:value<=2?Mode::Text:Mode::All;}
constexpr Anchor SettingAnchor(int value){return value==2||value==4?Anchor::World:Anchor::Head;}
constexpr int NextSetting(int value,int direction){
    return ((ValidSetting(value)?value:kDefaultSetting)+kSettingCount+(direction<0?-1:1))%kSettingCount;
}
inline constexpr std::array<std::string_view,kSettingCount> kSettingLabels{"OFF","TEXT / HEAD","TEXT / WORLD","ALL / HEAD","ALL / WORLD"};
constexpr std::string_view SettingLabel(int value){return kSettingLabels[static_cast<std::size_t>(ValidSetting(value)?value:0)];}

enum class Source : std::uint8_t { Voiced, Literal, Popup };
enum class Channel : std::uint8_t { Dialogue=0, Prompt=1 };
constexpr bool Shows(Mode mode,Source source){
    return mode==Mode::All||(mode==Mode::Text&&source!=Source::Voiced);
}

// ---------------------------------------------------------------------------
// Owned strings
// ---------------------------------------------------------------------------
struct Strings {
    flow::IniSections dialog;  // system/hpdialog.<lang> [all]: dialogue id -> line
    flow::IniSections pickup;  // system/pickup.<lang> [all]: prompt key -> text
    bool Loaded()const{return !dialog.empty()||!pickup.empty();}
};
inline bool LoadStrings(const std::filesystem::path& root,Strings* out,std::string* error=nullptr,std::string_view language="int"){
    if(!out)return false;
    Strings s;const std::string ext(language);
    if(!flow::LoadIniStrings(root/("system/hpdialog."+ext),&s.dialog,error)||
       !flow::LoadIniStrings(root/("system/pickup."+ext),&s.pickup,error))return false;
    *out=std::move(s);return true;
}
inline const std::map<std::string,std::string>& DialogSection(const Strings& s){
    static const std::map<std::string,std::string> empty;
    const auto found=s.dialog.find("all");
    return found==s.dialog.end()?empty:found->second;
}
// Retail DeliverDialog: instr(caps(dialogID),"EMOTIV")==-1 gates the subtitle.
inline bool IsEmotiveId(std::string_view id){
    constexpr std::string_view kEmotive="EMOTIV";
    if(id.size()<kEmotive.size())return false;
    for(std::size_t i=0;i+kEmotive.size()<=id.size();++i){
        std::size_t k=0;
        while(k<kEmotive.size()&&(id[i+k]>='a'&&id[i+k]<='z'?char(id[i+k]-32):id[i+k])==kEmotive[k])++k;
        if(k==kEmotive.size())return true;
    }
    return false;
}
// hpdialog.int line for a dialogue/sound id ("111DumbledoreInfo1", "HAG_012").
// Emote ids ("EmotiveRon3", "EmotiveDracoMalfoy11") have no caption, as in retail.
inline std::string DialogueText(const Strings& s,std::string_view id){
    if(IsEmotiveId(id))return {};
    return flow::Localize(s.dialog,"all",id);
}

// Prompts that name PC keys get the VR control of the scene that raises them
// (UpdateFrontEnd: the right trigger is the confirm input that bumps Malfoy and,
// without a tracked free hand, catches the key; chess squares are picked with the
// wand ray and committed with the trigger). Other keys are shown as authored.
struct VrPrompt { std::string_view key, text; };
// WarnTrigger and lesson hints name PC keys: the same help with the VR controls
// (A jumps, B pauses, the right trigger casts, holds and throws, the left stick flies and sprints).
inline constexpr std::array<VrPrompt,13> kVrPrompts{{
    {"ingame_help_03","Press A"},
    {"ingame_help_05","Hold the trigger to grab a Wizard Cracker, release it to throw"},
    {"ingame_help_08","Press B, then choose FOLIO MAGI"},
    {"ingame_help_11","To cast a spell:"},
    {"ingame_help_12","Hold the right trigger, trace the spell and release"},
    {"ingame_help_16","The right stick turns and climbs"},
    {"ingame_help_18","Left stick flies, click it to SPEED UP"},
    {"ingame_help_19","Release the left stick to SLOW DOWN"},
    {"catch_snitch_text_01","Reach out with your right hand and grip the Snitch!"},
    {"catch_snitch_text_02","Reach out with your right hand and grip the Snitch!"},
    {"ingame_help_25","Point the wand at a square and pull the trigger"},  // quest_chess_fx kHelpPopupKey
    {"hit_malfoy_text","Pull the trigger to bump Malfoy!"},                 // remchase kBumpPromptKey
    {"flying_key_text_02","Grab the Key or pull the trigger!"},             // flykeys kCatchPromptKey
}};
// The VR wording (when the key has one) or the owned pickup.int text.
// Prompts the original game has no text for.
inline constexpr std::string_view kSteerByHandKey="hpvr_steer_hand",kSteerByLookKey="hpvr_steer_look",kFluteKey="hpvr_flute";
inline constexpr std::array<VrPrompt,3> kOwnPrompts{{
    {kSteerByHandKey,"Point your right hand to steer. The right stick climbs too"},
    {kSteerByLookKey,"Look where you want to fly. The right stick climbs and dives"},
    {kFluteKey,"Hold the flute to your mouth and hold the trigger to play"},
}};
inline std::string PromptText(const Strings& s,std::string_view key){
    const auto folded=dialogue::CueKey(key);
    for(const auto& p:kVrPrompts)if(p.key==folded)return std::string(p.text);
    for(const auto& p:kOwnPrompts)if(p.key==folded)return std::string(p.text);
    return flow::Localize(s.pickup,"all",key);
}

// Text of a cutscene TALK/SAY argument: a dialogue id (bare, "<id>" or matched
// subtitle text) gives its hpdialog line; a literal sentence (HF2 CutScene1's
// Crabbe guard) is shown as authored, the retail Localize-miss subtitle. Emote
// markers "(anim)" are dropped. Empty when nothing is printable.
inline std::string CutsceneLineText(const Strings& s,std::string_view argument){
    const auto& lines=DialogSection(s);
    // A literal sentence is the dialogID itself, so the retail EMOTIV gate applies to it too.
    if(const auto literal=dialogue::LiteralLine(argument,lines))return IsEmotiveId(*literal)?std::string{}:*literal;
    const auto id=dialogue::Resolve(argument,lines);
    return id.empty()?std::string{}:DialogueText(s,id);
}

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------
inline constexpr float kVoicedTailSeconds=.35F;   // keep the caption a beat past the voice
inline constexpr float kMinimumSeconds=1.5F;
inline constexpr float kPromptSeconds=4.0F;       // a prompt with no authored hide
inline constexpr float kHeldPromptSeconds=30.0F;  // cap for a prompt its scene hides (GameCatch)
// Voiced: the clip length plus a tail. Unvoiced: retail DeliverDialog's 3 s.
constexpr float LineSeconds(Source source,float voice_seconds){
    if(source==Source::Voiced)return std::max(kMinimumSeconds,voice_seconds+kVoicedTailSeconds);
    if(source==Source::Literal)return dialogue::kLiteralLineSeconds;
    return voice_seconds>0?voice_seconds:kPromptSeconds;
}

// ---------------------------------------------------------------------------
// Layout (640x480 menu frame, front-end 5x7 font)
// ---------------------------------------------------------------------------
inline constexpr std::size_t kColumns=44, kMaxLines=3;
inline constexpr float kGlyphScale=1.8F;                 // 9 x 12.6 glyphs, as the error notice
inline constexpr float kAdvance=6*kGlyphScale, kLinePitch=17;
inline constexpr float kPadding=8;
inline constexpr float kDialogueBottom=468, kPromptTop=36;
// Every glyph and both backing boxes.
inline constexpr std::size_t kQuadCapacity=2*(1+kColumns*kMaxLines);
inline constexpr std::size_t kVertexCapacity=6*kQuadCapacity;
inline constexpr std::uint32_t kBoxTint=0x0c0a08, kDialogueTint=0xffffff, kPromptTint=0xffe164;

// Wrapped glyph pages of at most kMaxLines lines each.
inline std::vector<std::vector<std::string>> Pages(std::string_view text){
    std::vector<std::vector<std::string>> pages;
    for(auto& line:flow::WrapGlyphText(text,kColumns)){
        if(pages.empty()||pages.back().size()==kMaxLines)pages.emplace_back();
        pages.back().push_back(std::move(line));
    }
    return pages;
}

struct Entry {
    std::vector<std::vector<std::string>> pages;
    std::vector<float> page_ends;  // cumulative seconds, by printable length
    Source source=Source::Voiced;
    float seconds=0, elapsed=0;
    std::size_t page=0;
};
// What the panel shows. `generation` changes whenever the drawn text changes
// (new line, page flip, expiry, hide), so the GPU buffer is rebuilt only then;
// `shown` counts new lines (a world-locked panel re-anchors on each).
struct Presenter {
    std::array<std::optional<Entry>,2> slots;
    std::uint64_t generation=0, shown=0;
    bool Show(Channel channel,std::string_view text,float seconds,Source source,Mode mode){
        if(!Shows(mode,source)||!(seconds>0))return false;
        Entry e;e.pages=Pages(text);if(e.pages.empty())return false;
        e.source=source;e.seconds=seconds;
        std::size_t total=0;for(const auto& p:e.pages)for(const auto& l:p)total+=std::max<std::size_t>(1,l.size());
        std::size_t done=0;
        for(const auto& p:e.pages){for(const auto& l:p)done+=std::max<std::size_t>(1,l.size());e.page_ends.push_back(seconds*float(done)/float(total));}
        slots[static_cast<std::size_t>(channel)]=std::move(e);++generation;++shown;return true;
    }
    void Hide(Channel channel){auto& s=slots[static_cast<std::size_t>(channel)];if(s){s.reset();++generation;}}
    void Clear(){if(Visible()){slots={};++generation;}}
    bool Showing(Channel channel)const{return slots[static_cast<std::size_t>(channel)].has_value();}
    bool Visible()const{return slots[0].has_value()||slots[1].has_value();}
    void Advance(float seconds){
        if(!(seconds>0))return;
        for(auto& s:slots){
            if(!s)continue;
            s->elapsed+=seconds;
            if(s->elapsed>=s->seconds){s.reset();++generation;continue;}
            std::size_t page=0;while(page+1<s->pages.size()&&s->elapsed>=s->page_ends[page])++page;
            if(page!=s->page){s->page=page;++generation;}
        }
    }
    const std::vector<std::string>* Lines(Channel channel)const{
        const auto& s=slots[static_cast<std::size_t>(channel)];
        return s?&s->pages[s->page]:nullptr;
    }
};

// One backing box per visible channel plus its glyphs, centred horizontally.
// Dialogue sits low in view, prompts high. `font`/`white` are front-end layers.
inline std::vector<FrontQuad> PanelQuads(const Presenter& p,std::uint32_t font,std::uint32_t white){
    std::vector<FrontQuad> out;
    for(const auto channel:{Channel::Dialogue,Channel::Prompt}){
        const auto* lines=p.Lines(channel);
        if(!lines||lines->empty())continue;
        std::size_t widest=0;for(const auto& l:*lines)widest=std::max(widest,l.size());
        const float text_w=float(widest)*kAdvance-kGlyphScale, text_h=float(lines->size()-1)*kLinePitch+7*kGlyphScale;
        const float box_w=text_w+2*kPadding, box_h=text_h+2*kPadding;
        const float box_x=320-box_w/2, box_y=channel==Channel::Dialogue?kDialogueBottom-box_h:kPromptTop;
        out.push_back({box_x,box_y,box_w,box_h,0,0,1,1,white,kBoxTint});
        const auto tint=channel==Channel::Dialogue?kDialogueTint:kPromptTint;
        for(std::size_t row=0;row<lines->size();++row){
            const auto& line=(*lines)[row];
            float x=320-(float(line.size())*kAdvance-kGlyphScale)/2;
            const float y=box_y+kPadding+float(row)*kLinePitch;
            for(const unsigned char ch:line){
                if(ch>32&&ch<127)out.push_back({x,y,5*kGlyphScale,7*kGlyphScale,
                    float(ch%16*16+2)/256,float(ch/16*16+2)/256,5.0F/256,7.0F/256,font,tint});
                x+=kAdvance;
            }
        }
    }
    return out;
}

// GameplayDialogueIndex (quest_scene.cpp) numbers gameplay_audio after the story pages and
// skips entry 1 (the basic-cast channel). Inverse: the sound name of a played
// dialogue index, empty for the five intro lines and the story pages.
inline std::string GameplayDialogueName(const FrontAssets& assets,std::size_t index){
    const auto first=FirstGameplayDialogueIndex(assets);
    if(index<first)return {};
    const auto k=index-first,i=k==0?0:k+1;
    return i<assets.gameplay_audio.size()?assets.gameplay_audio[i].object_name:std::string{};
}
} // namespace hpvr::quest::subtitles
