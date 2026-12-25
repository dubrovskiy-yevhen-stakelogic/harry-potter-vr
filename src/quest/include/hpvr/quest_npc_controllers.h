#pragma once

// Small retail NPC controllers shared by the chapter-2/3 maps:
//  - ambient animals and idle baseChars (HarryPotter.pig / HarryPotter.Goat
//    `auto state pause`, baseChar `state patrol` idleLoop for a pawn with no
//    patrol path, e.g. Hub2.H2Hagrid on Lev2_Fire2 / Lev2_fire1);
//  - the lesson teacher's poses (HPBase.SpellLearnTrigger TeacherSpeaks,
//    TeacherDrawsSpell and the talk_pos / talk_neg judge loops);
//  - cutscene nav points carried by a mover through its AttachTag
//    (Engine.Mover.PostBeginPlay SetBase; Lev2_Quid1 spinMoverNav,
//    dollyMoverNav and BehindTowerMoverNav).
// Everything is data: class names, clip names, timings and sounds come from the retail
// UnrealScript, the per-actor values from the owned census. No scene types are used here, so the
// host tests drive the controllers directly.

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::npcs {

inline std::string Fold(std::string_view value){
    std::string out(value);
    for(auto& c:out)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
    return out;
}

// ---------------------------------------------------------------------------
// Ambient animals and idle baseChars.

enum class AmbientScript : std::uint8_t { pig, goat, idle_loop };

// pig.uc: PlaySound(sound'HPSounds.critters_sfx.pig_squeal1',,3.2,true,1000.0,0.5).
struct AmbientSound {
    std::string_view name;
    float volume = 1, radius_uu = 0, pitch = 1;
};
inline constexpr AmbientSound kPigSqueal{"pig_squeal1", 3.2F, 1000.0F, 0.5F};

// The classes whose own state code animates them (no IdleAnimName use).
constexpr std::optional<AmbientScript> AnimalScriptForClass(std::string_view folded_class){
    if(folded_class=="harrypotter.pig")return AmbientScript::pig;
    if(folded_class=="harrypotter.goat")return AmbientScript::goat;
    return std::nullopt;
}
constexpr bool IsAmbientAnimalClass(std::string_view folded_class){return AnimalScriptForClass(folded_class).has_value();}

// Clips each script names (folded, retail spelling). The cast loader cooks
// exactly these for the actor, so no other map's cook changes.
inline constexpr std::array<std::string_view,2> kPigClips{"breath","lookup"};
inline constexpr std::array<std::string_view,4> kGoatClips{"idle","lookaround","graze","lookup"};
inline std::span<const std::string_view> ScriptClips(AmbientScript script){
    if(script==AmbientScript::pig)return kPigClips;
    if(script==AmbientScript::goat)return kGoatClips;
    return {};
}
inline bool IsScriptClip(AmbientScript script,std::string_view folded_clip){
    const auto clips=ScriptClips(script);
    return std::ranges::find(clips,folded_clip)!=clips.end();
}

// Deterministic frand() stand-in (xorshift32): one stream per actor, seeded by
// its export reference, so a playthrough is reproducible.
struct Frand {
    std::uint32_t state = 0x9e3779b9U;
    static Frand Seeded(std::int32_t reference){
        Frand f;f.state^=static_cast<std::uint32_t>(reference)*2654435761U;if(!f.state)f.state=1;
        for(int i=0;i<3;++i)(void)f.Next();
        return f;
    }
    float Next(){
        state^=state<<13;state^=state>>17;state^=state<<5;
        return static_cast<float>(state>>8)*(1.0F/16777216.0F);  // [0,1)
    }
};

// A pose change for the caller to apply to its character draw. `clip` is the
// retail sequence name (folded); the caller maps it onto its cooked clips.
struct AmbientCommand {
    bool pose = false;
    std::string clip;
    bool loop = true;
    std::optional<AmbientSound> sound;
};

// nullopt: the actor has no such cooked clip. A missing PlayAnim clip then
// finishes at once (FinishAnim on nothing), a missing loop keeps the pose.
using ClipDuration = std::function<std::optional<float>(std::string_view)>;

struct AmbientActor {
    AmbientScript script = AmbientScript::pig;
    std::int32_t actor = 0;
    std::string idle_clip;   // idle_loop: the instance IdleAnimName
    Frand rng;
    unsigned step = 0;       // label inside the state code; 0 = Begin
    float timer = 0;         // latent sleep()/FinishAnim() remaining
    float clip_time = 0;     // seconds into the current sequence
    float goatstuff = 0;
    std::string clip;
    bool loop = true;
};

inline AmbientActor MakeAmbientActor(AmbientScript script,std::int32_t reference,std::string idle_clip={}){
    AmbientActor a;a.script=script;a.actor=reference;a.idle_clip=Fold(idle_clip);a.rng=Frand::Seeded(reference);
    return a;
}

// CutCapture/CutRelease: a cutscene that casts the actor leaves its state;
// CutRelease's GotoState(CutSaveState) re-enters the state at Begin.
inline void RestartAmbient(AmbientActor& a){a.step=0;a.timer=0;a.clip.clear();}

namespace detail {
inline void Pose(AmbientActor& a,AmbientCommand& out,std::string_view clip,bool loop){
    // LoopAnim of the sequence already looping keeps its frame; anything else restarts.
    if(loop&&a.loop&&a.clip==clip)return;
    a.clip=std::string(clip);a.loop=loop;a.clip_time=0;
    out.pose=true;out.clip=a.clip;out.loop=loop;
}
inline float Duration(const ClipDuration& durations,std::string_view clip){
    const auto d=durations?durations(clip):std::nullopt;
    return d&&std::isfinite(*d)&&*d>0?*d:0.0F;
}
}  // namespace detail

// One tick of the actor's state code. Zero-time steps (the while(true) loop
// back to LoopAnim) run in the same tick; overshoot carries into the next wait.
inline AmbientCommand AdvanceAmbient(AmbientActor& a,float seconds,const ClipDuration& durations){
    AmbientCommand out;
    if(!std::isfinite(seconds)||seconds<0)seconds=0;
    a.clip_time+=seconds;a.timer-=seconds;
    for(unsigned guard=0;guard<8;++guard){
        if(a.step!=0&&a.timer>0)break;
        if(a.script==AmbientScript::idle_loop){
            // baseChar patrol, !bFollowPatrolPoints && firstPath=='': idleLoop: loopAnim(idleAnimName).
            if(!a.idle_clip.empty())detail::Pose(a,out,a.idle_clip,true);
            a.step=1;a.timer=std::numeric_limits<float>::infinity();break;
        }
        if(a.script==AmbientScript::pig){
            switch(a.step){
            case 0: detail::Pose(a,out,"breath",true);a.timer+=2+a.rng.Next()*3;a.step=1;break;   // loopanim; sleep(2+frand()*3)
            case 1: detail::Pose(a,out,"lookup",false);a.timer+=detail::Duration(durations,"lookup");a.step=2;break;  // playanim; finishanim
            default:
                if(a.rng.Next()>=0.5F)out.sound=kPigSqueal;
                a.step=0;break;
            }
            if(a.step==0)a.timer=std::min(a.timer,0.0F);
            continue;
        }
        // Goat.uc
        switch(a.step){
        case 0: detail::Pose(a,out,"idle",true);a.timer+=1+a.rng.Next()*3;a.step=1;break;           // loopanim('idle'); sleep(1+frand()*3)
        case 1:
            a.goatstuff=a.rng.Next();
            if(a.goatstuff>0.5F){detail::Pose(a,out,"lookaround",true);a.timer+=2;a.step=2;}       // loopanim; sleep(2)
            else if(a.goatstuff<0.5F){detail::Pose(a,out,"graze",true);a.timer+=1+a.rng.Next()*5;a.step=4;}  // loopanim; sleep(1+frand()*5)
            else {a.step=0;a.timer=std::min(a.timer,0.0F);}
            break;
        case 2: {
            // FinishAnim on a looping sequence lets the current loop run out.
            const float d=detail::Duration(durations,a.clip);
            const float into=d>0?std::fmod(std::max(0.0F,a.clip_time+a.timer),d):0;
            a.timer+=into>0?d-into:0;a.step=3;break;
        }
        case 4: detail::Pose(a,out,"lookup",false);a.timer+=detail::Duration(durations,"lookup");a.step=3;break;
        default: a.step=0;a.timer=std::min(a.timer,0.0F);break;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Lesson teacher (HPBase.SpellLearnTrigger).

// TeacherDrawsSpell: PlayAnim per spell class. spellAloho goes to the teacher's
// own SpellLesson state instead (no clip here).
constexpr std::string_view TeacherSpellClip(std::string_view folded_spell_class){
    if(folded_spell_class=="spellflip")return "flipendo";
    if(folded_spell_class=="spellaloho")return "alolesson";  // Teacher.GotoState('SpellLesson')
    if(folded_spell_class=="spellincendio")return "incendio";
    if(folded_spell_class=="spelllev")return "wingardium";
    if(folded_spell_class=="spelllumas")return "lumos";
    return {};
}
// State Draw: teacher.loopanim('talk_pos'|'talk_neg'); sleep(3.0); loopanim('breathe').
inline constexpr float kTeacherJudgeSeconds = 3.0F;
inline constexpr std::array<std::string_view,3> kTeacherJudgeClips{"talk","talk_pos","talk_neg"};

struct TeacherPose {
    enum class Phase : std::uint8_t { rest, demonstrate, judge };
    Phase phase = Phase::rest;
    std::string spell_clip;     // TeacherSpellClip of the lesson
    float timer = 0;
    bool speech_seen = false;   // the demonstration's line has started
    bool demonstrate_next = false;
};
struct TeacherCommand {
    bool pose = false;
    std::string clip;  // retail name: talk, talk_pos, talk_neg, breathe or the spell clip
    bool loop = true;
};

// State Template: TeacherSpeaks (loopanim talk) then TeacherDrawsSpell
// (PlayAnim of the spell) on the same tick, so the spell clip shows; a teacher
// without that clip keeps talking. sleep(fSoundDuration); loopanim('breathe').
inline TeacherCommand TeacherDemonstrate(TeacherPose& t,bool has_spell_clip){
    t.phase=TeacherPose::Phase::demonstrate;t.speech_seen=false;t.demonstrate_next=false;t.timer=0;
    if(has_spell_clip&&!t.spell_clip.empty())return {true,t.spell_clip,false};
    return {true,"talk",true};
}
// Draw scoring: talk_pos on a pass, talk_neg on a fail, for 3 s. A lesson that
// goes on demonstrates again afterwards (GotoState('Template')).
inline TeacherCommand TeacherJudge(TeacherPose& t,bool passed,bool lesson_continues){
    t.phase=TeacherPose::Phase::judge;t.timer=kTeacherJudgeSeconds;t.demonstrate_next=lesson_continues;t.speech_seen=false;
    return {true,passed?"talk_pos":"talk_neg",true};
}
inline TeacherCommand TeacherRest(TeacherPose& t){t=TeacherPose{TeacherPose::Phase::rest,t.spell_clip};return {true,"breathe",true};}

inline TeacherCommand AdvanceTeacher(TeacherPose& t,float seconds,bool speech_busy,bool has_spell_clip){
    if(!std::isfinite(seconds)||seconds<0)seconds=0;
    if(t.phase==TeacherPose::Phase::judge){
        t.timer-=seconds;if(t.timer>0)return {};
        if(t.demonstrate_next)return TeacherDemonstrate(t,has_spell_clip);
        return TeacherRest(t);
    }
    if(t.phase==TeacherPose::Phase::demonstrate){
        t.speech_seen=t.speech_seen||speech_busy;t.timer+=seconds;
        // The intro/feedback line ends the releasenstration; with no line at all
        // (missing audio) retail sleeps 5 s (SayIntro's fallback duration).
        if((t.speech_seen&&!speech_busy)||(!t.speech_seen&&t.timer>=5.0F))return TeacherRest(t);
    }
    return {};
}

// ---------------------------------------------------------------------------
// Cutscene nav points riding a mover (AttachTag).

struct MoverNavRider { std::int32_t mover = 0, actor = 0; };

constexpr bool IsCutsceneNavClass(std::string_view folded_class){
    return folded_class=="hpbase.cutcamerapos"||folded_class=="hpbase.cutmark"||folded_class=="hpbase.cutdest";
}

// Engine.Mover.PostBeginPlay: foreach AllActors(class'Actor',Act,AttachTag)
// Act.SetBase(self). Only the cutscene nav points are bound here; props,
// emitters and sounds have their own AttachTag riders (world_audio/world_fx).
inline std::vector<MoverNavRider> BindMoverNavRiders(const wand::Hp1ActorVisualCensus& census){
    std::vector<MoverNavRider> riders;
    if(census.status!=wand::Hp1ProfileStatus::ok)return riders;
    for(const auto& mover:census.actors){
        const auto cls=Fold(mover.qualified_class_name);
        if(!cls.ends_with("mover"))continue;
        std::string attach;
        for(const auto& p:mover.serialized_properties)
            if(Fold(p.name)=="attachtag"&&p.text_value_serialized)attach=Fold(p.text_value);
        if(attach.empty()||attach=="none")continue;
        for(const auto& a:census.actors)
            if(a.actor_reference!=mover.actor_reference&&IsCutsceneNavClass(Fold(a.qualified_class_name))&&Fold(a.tag)==attach)
                riders.push_back({mover.actor_reference,a.actor_reference});
    }
    return riders;
}

}  // namespace hpvr::quest::npcs
