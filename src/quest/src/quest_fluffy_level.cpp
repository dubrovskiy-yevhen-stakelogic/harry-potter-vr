#include "hpvr/quest_fluffy_level.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <sstream>

namespace hpvr::quest::fluffy_level {
namespace {
std::string Fold(std::string_view text){
    std::string result(text);
    for(auto& c:result)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
    return result;
}
const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor,std::string_view name,std::int64_t index=-1){
    const auto folded=Fold(name);
    for(const auto& p:actor.serialized_properties)if(p.array_index==index&&Fold(p.name)==folded)return &p;
    return nullptr;
}
std::uint32_t Bits(const wand::Hp1ClassDefaultProperty& p){
    return std::uint32_t(p.value[0])|(std::uint32_t(p.value[1])<<8U)|(std::uint32_t(p.value[2])<<16U)|(std::uint32_t(p.value[3])<<24U);
}
float Float(const wand::Hp1ActorVisual& actor,std::string_view name,float fallback){
    const auto* p=Property(actor,name);
    if(!p||p->value.size()!=4)return fallback;
    const float value=std::bit_cast<float>(Bits(*p));
    return std::isfinite(value)?value:fallback;
}
int Int(const wand::Hp1ActorVisual& actor,std::string_view name,int fallback){
    const auto* p=Property(actor,name);
    if(!p||p->value.empty())return fallback;
    if(p->value.size()==1)return p->value[0];
    if(p->value.size()!=4)return fallback;
    return static_cast<int>(std::bit_cast<std::int32_t>(Bits(*p)));
}
bool Bool(const wand::Hp1ActorVisual& actor,std::string_view name,bool fallback){
    const auto* p=Property(actor,name);
    return p&&p->boolean_value_serialized?p->boolean_value:fallback;
}
Vec Location(const wand::Hp1ActorVisual& a){return {a.location_unreal.x,a.location_unreal.y,a.location_unreal.z};}
std::string Tag(const wand::Hp1ActorVisual& a){
    const auto cls=Fold(a.qualified_class_name);
    return Fold(a.tag.empty()?cls.substr(cls.find_last_of('.')+1):a.tag);
}
bool Fail(std::string* error,const char* message){if(error)*error=message;return false;}
std::string Trim(std::string_view text){
    while(!text.empty()&&(text.front()==' '||text.front()=='\t'))text.remove_prefix(1);
    while(!text.empty()&&(text.back()==' '||text.back()=='\t'||text.back()=='\r'||text.back()=='\n'))text.remove_suffix(1);
    return std::string(text);
}
std::string_view PantSound(std::uint32_t& random){
    random^=random<<13;random^=random>>17;random^=random<<5;
    return kPantSounds[(random>>8)%kPantSounds.size()];
}
}  // namespace

bool IsLevelStem(std::string_view stem){return Fold(stem)==kMapStem;}

bool IsCastClass(std::string_view cls){
    return cls=="hub5.fluffy"||cls=="hub5.harryl502"||cls=="tut1.tut1ron"||cls=="tut1.tut1hermione"||
        cls=="tut3.tut3hermione"||cls=="tut1.cutharry"||cls.starts_with("harrypotter.gen_fem_")||
        cls.starts_with("harrypotter.gen_male_");
}

const std::vector<std::string_view>& Clips(){
    static const std::vector<std::string_view> clips{
        "bodybreath","fullbark","fullgrowl","fullblink","fullsleep","fullsleeptwitch","fullwake","fullfall",
        "fullonground","headlfallasleep","headmfallasleep","headrfallasleep","fullatttackleft","fullatttackleft2",
        "fullatttackmid","fullatttackright","fullatttackright2","fluteplay","trans2flute","transfromflute",
        "scared","scared1","scared2a","scared2b","panic","look4"};
    return clips;
}

std::string NormalizeLevelStem(std::string_view name){
    return QuestLevelStem(Trim(name));
}

bool Load(const wand::Hp1ActorVisualCensus& census,Level& output,std::string* error){
    if(census.status!=wand::Hp1ProfileStatus::ok)return Fail(error,"census");
    Level level;
    const wand::Hp1ActorVisual* boss=nullptr;
    unsigned harry_count=0,encounters=0;
    for(const auto& a:census.actors){
        const auto cls=Fold(a.qualified_class_name);const auto tag=Tag(a);
        if(cls=="hub5.fluffy"){if(boss)return Fail(error,"two fluffy actors");boss=&a;}
        else if(cls=="hub5.harryl502"){++harry_count;level.harry_actor=a.actor_reference;}
        else if(cls=="engine.blockplayer"){
            BlockBox box;box.actor=a.actor_reference;box.tag=tag;box.center=Location(a);box.yaw_units=float(a.rotation_units[1]);
            // Census fields fall back to Actor defaults (radius 22, height 22) when unset.
            box.half={a.collision_radius_serialized?a.collision_radius:22.F,Float(a,"CollisionWidth",0),
                a.collision_height_serialized?a.collision_height:22.F};
            box.box=Int(a,"CollideType",0)==2;
            if(!box.box)box.half[1]=box.half[0];
            if(!fluffy::Finite(box.center)||!fluffy::Finite(box.half)||box.half[0]<0||box.half[1]<0||box.half[2]<0)
                return Fail(error,"blockplayer extent");
            level.blockers.push_back(std::move(box));
        }else if(cls=="hpbase.triggerchangeactorprops"){
            ChangeActorProps change{a.actor_reference,tag,Fold(a.event),Int(a,"iNewColActors",0),Int(a,"iNewBlockActors",0),Int(a,"iNewBlockPlayers",0)};
            if(change.event=="none")change.event.clear();
            level.prop_changers.push_back(std::move(change));
        }else if(cls=="hpbase.bossencountertrigger"){
            ++encounters;auto& e=level.encounter;e.actor=a.actor_reference;e.tag=tag;e.event=Fold(a.event);
            if(e.event=="none")e.event.clear();
            e.yaw_units=float(a.rotation_units[1]);e.fixed_face=Bool(a,"bFixedFaceDirection",false);
            e.can_cast=Bool(a,"bCanCast",false);e.lock_on=Bool(a,"bHarryShouldLockOntoBoss",false);
            e.keep_fixed=Bool(a,"bKeepHarryFixed",false);
        }else if(cls=="engine.mover"&&tag==kTrapdoorTag)level.trapdoors.push_back(a.actor_reference);
        else if(cls=="engine.mover"&&tag==kDoorsTag)level.doors.push_back(a.actor_reference);
        else if(cls=="hpbase.cutscene"){
            for(const auto& p:a.serialized_properties){
                if(!p.text_value_serialized||!Fold(p.name).starts_with("cast"))continue;
                const auto command=Fold(Trim(p.text_value));
                if(!command.starts_with("changelevel "))continue;
                if(tag!=kSleepEvent)return Fail(error,"unexpected changelevel");
                level.sleep_cutscene=a.actor_reference;level.exit_stem=QuestLevelStem(std::string_view(command).substr(12));
            }
            for(const auto& p:a.serialized_properties)
                if(p.text_value_serialized&&Fold(p.name).starts_with("cast")&&Fold(Trim(p.text_value))=="trigger bossencountertrigger")
                    level.intro_cutscene=a.actor_reference;
        }
    }
    if(!boss)return Fail(error,"no fluffy");
    if(harry_count!=1)return Fail(error,"harryl502 count");
    if(encounters!=1)return Fail(error,"boss encounter trigger count");
    if(!level.sleep_cutscene||level.exit_stem.empty())return Fail(error,"no fluffysleep exit");
    auto& c=level.boss;
    c.location=Location(*boss);c.yaw_units=float(boss->rotation_units[1]);
    c.listen={Float(*boss,"ListenTimeL",11),Float(*boss,"ListenTimeM",7),Float(*boss,"ListenTimeR",4)};
    c.sleep={Float(*boss,"SleepTimeL",20),Float(*boss,"SleepTimeM",9),Float(*boss,"SleepTimeR",2)};
    c.attack_distance=Float(*boss,"AttackDist",285);c.attack_timer=Float(*boss,"fAttackTimerStart",5);
    level.rear_rate=Float(*boss,"fAttackRearAnimRate",.5F);level.lunge_rate=Float(*boss,"fAttackLungeAnimRate",1.F);
    if(!(level.rear_rate>0&&level.rear_rate<=10&&level.lunge_rate>0&&level.lunge_rate<=10))return Fail(error,"fluffy attack rates");
    level.fluffy_actor=boss->actor_reference;
    level.fluffy_collision_radius=boss->collision_radius_serialized?boss->collision_radius:115.F;
    if(!fluffy::Valid(c))return Fail(error,"fluffy config");
    output=std::move(level);
    if(error)error->clear();
    return true;
}

bool Overlaps(const BlockBox& box,const Vec& point,float radius,float half_height){
    if(box.destroyed||!box.block_players)return false;
    const float yaw=fluffy::Radians(box.yaw_units),dx=point[0]-box.center[0],dy=point[1]-box.center[1];
    if(std::abs(point[2]-box.center[2])>=box.half[2]+half_height)return false;
    if(!box.box)return std::hypot(dx,dy)<box.half[0]+radius;
    const float lx=dx*std::cos(yaw)+dy*std::sin(yaw),ly=-dx*std::sin(yaw)+dy*std::cos(yaw);
    return std::abs(lx)<box.half[0]+radius&&std::abs(ly)<box.half[1]+radius;
}

Vec ResolvePlayer(const std::vector<BlockBox>& boxes,const Vec& point,float radius,float half_height){
    auto p=point;
    for(unsigned pass=0;pass<4;++pass){
        bool moved=false;
        for(const auto& box:boxes){
            if(!Overlaps(box,p,radius,half_height))continue;
            const float yaw=fluffy::Radians(box.yaw_units),cs=std::cos(yaw),sn=std::sin(yaw);
            const float dx=p[0]-box.center[0],dy=p[1]-box.center[1];
            if(!box.box){
                const float d=std::hypot(dx,dy),target=box.half[0]+radius+.01F;
                const float ux=d>1.e-4F?dx/d:1.F,uy=d>1.e-4F?dy/d:0.F;
                p[0]=box.center[0]+ux*target;p[1]=box.center[1]+uy*target;moved=true;continue;
            }
            float lx=dx*cs+dy*sn,ly=-dx*sn+dy*cs;
            const float px=box.half[0]+radius-std::abs(lx),py=box.half[1]+radius-std::abs(ly);
            if(px<py)lx=(lx<0?-1.F:1.F)*(box.half[0]+radius+.01F);
            else ly=(ly<0?-1.F:1.F)*(box.half[1]+radius+.01F);
            p[0]=box.center[0]+lx*cs-ly*sn;p[1]=box.center[1]+lx*sn+ly*cs;moved=true;
        }
        if(!moved)break;
    }
    return p;
}

unsigned DestroyTagged(std::vector<BlockBox>& boxes,std::string_view tag){
    unsigned count=0;const auto folded=Fold(tag);
    for(auto& box:boxes)if(!box.destroyed&&box.tag==folded){box.destroyed=true;++count;}
    return count;
}

unsigned Apply(const ChangeActorProps& change,std::vector<BlockBox>& boxes){
    if(change.event.empty()||(change.collide_actors==0&&change.block_actors==0&&change.block_players==0))return 0;
    const auto pick=[](int value,bool current){return value==1?true:value==-1?false:current;};
    unsigned count=0;
    for(auto& box:boxes)if(!box.destroyed&&box.tag==change.event){
        box.collide_actors=pick(change.collide_actors,box.collide_actors);
        box.block_actors=pick(change.block_actors,box.block_actors);
        box.block_players=pick(change.block_players,box.block_players);++count;
    }
    return count;
}

bool Start(Runtime& runtime,const Level& level,std::uint32_t seed){
    Runtime next;next.level=level;
    if(!fluffy::Initialize(next.boss,next.level.boss,seed))return false;
    runtime=std::move(next);return true;
}

bool HandleActorTrigger(Runtime& r,std::int32_t reference,FrameOutput& out){
    if(reference==0)return false;
    if(reference==r.level.encounter.actor){
        // ProcessTrigger disables the trigger: the encounter starts once.
        if(r.level.encounter.disabled)return true;
        r.level.encounter.disabled=true;r.encounter=true;
        r.face_fixed=r.level.encounter.fixed_face;r.face_yaw_units=r.level.encounter.yaw_units;
        r.can_cast=r.level.encounter.can_cast;out.hud_visible=true;
        return true;
    }
    for(const auto& change:r.level.prop_changers)if(change.actor==reference){(void)Apply(change,r.level.blockers);return true;}
    return false;
}

FrameOutput Advance(Runtime& r,const FrameInput& in){
    FrameOutput out;
    const auto& c=r.level.boss;
    // Retail PlaySound runs on the head/body actor (or Harry for the flute): keep the source.
    const auto cue=[&out](std::string_view name,const Vec& at){out.sounds.push_back(name);out.sound_sources.push_back(at);};
    const bool valid=fluffy::Finite(in.harry)&&std::isfinite(in.seconds)&&in.seconds>=0;
    if(valid&&in.released&&flute::CutRelease(r.flute,r.flute_config,in.harry,c.location))out.flute=flute::Change::Equipped;
    if(valid){
        const auto change=flute::Update(r.flute,r.flute_config,in.trigger_held,in.near_mouth,in.cutscene);
        if(change==flute::Change::Started){
            out.flute=change;out.stop_flute_sound=true;
            out.play=fluffy::PlayFlute(r.boss,c,in.harry);
            cue(out.play.lulled?flute::kHitSound:flute::kMissSound,in.harry);
        }else if(change==flute::Change::Stopped){
            out.flute=change;out.stop_flute_sound=true;
            const auto woke=fluffy::StopFlute(r.boss);
            for(unsigned i=0;i<fluffy::kHeads;++i)if(woke[i])cue(PantSound(r.boss.random),fluffy::HeadLocation(c,i));
        }
    }
    // Cutscenes own Harry's pose; keep the dog from lunging at a scripted Harry.
    const Vec far{c.location[0]+1.e5F,c.location[1],c.location[2]};
    out.boss=fluffy::Advance(r.boss,c,r.timings,valid&&!in.cutscene?in.harry:far,valid?in.seconds:0);
    const auto& step=out.boss;
    // The fullatttack* clips carry only AttackRearFinish/AttackDamage: barks and snarls come
    // from the idle fullbark/fullgrowl head notifies, not from the attack start.
    for(unsigned i=0;i<fluffy::kHeads;++i){
        if(step.bark[i])cue(kBarkSounds[i],fluffy::HeadLocation(c,i));
        if(step.growl[i])cue(kSnarlSounds[i],fluffy::HeadLocation(c,i));
    }
    if(step.bite_head>=0)cue(kBiteSound,fluffy::HeadLocation(c,static_cast<unsigned>(step.bite_head)));
    out.damage=step.damage;
    for(unsigned i=0;i<fluffy::kHeads;++i)if(step.pant[i])cue(PantSound(r.boss.random),fluffy::HeadLocation(c,i));
    if(step.fall_started){cue(kFallSound,c.location);out.haptic=true;}
    if(step.defeated&&!r.won){
        r.won=true;out.collision_off=true;
        out.blockers_removed=DestroyTagged(r.level.blockers,kBlockTag);
        out.dispatch.emplace_back(kSleepEvent);
    }
    out.hud_visible=r.encounter&&!r.won;
    out.hud=fluffy::HudBars(r.boss);
    out.locomotion_locked=flute::LocomotionLocked(r.flute);
    out.jump_allowed=!valid||flute::JumpAllowed(r.flute_config,in.harry,c.location);
    out.wand_hidden=flute::WandHidden(r.flute);
    return out;
}

std::string Serialize(const Runtime& r){
    std::ostringstream out;
    out<<"fluffylevel1 "<<r.encounter<<' '<<r.won<<' '<<r.flute.equipped<<' '<<r.level.encounter.disabled<<' '<<r.level.blockers.size();
    for(const auto& b:r.level.blockers)out<<' '<<b.destroyed<<b.collide_actors<<b.block_actors<<b.block_players;
    out<<'\n'<<fluffy::Serialize(r.boss);
    return out.str();
}

bool Restore(Runtime& r,std::string_view text){
    if(text.size()>4096)return false;
    const auto split=text.find('\n');if(split==std::string_view::npos)return false;
    std::istringstream in{std::string(text.substr(0,split))};
    std::string magic;bool encounter=false,won=false,equipped=false,disabled=false;std::size_t count=0;
    in>>magic>>encounter>>won>>equipped>>disabled>>count;
    if(!in||magic!="fluffylevel1"||count!=r.level.blockers.size())return false;
    auto blockers=r.level.blockers;
    for(auto& b:blockers){
        std::string flags;in>>flags;
        if(!in||flags.size()!=4||flags.find_first_not_of("01")!=std::string::npos)return false;
        b.destroyed=flags[0]=='1';b.collide_actors=flags[1]=='1';b.block_actors=flags[2]=='1';b.block_players=flags[3]=='1';
    }
    std::string extra;if(in>>extra)return false;
    auto boss=r.boss;if(!fluffy::Restore(boss,text.substr(split+1)))return false;
    r.boss=boss;r.level.blockers=std::move(blockers);r.encounter=encounter;r.won=won;
    r.flute.equipped=equipped;r.flute.playing=false;r.level.encounter.disabled=disabled;
    if(encounter){r.face_fixed=r.level.encounter.fixed_face;r.face_yaw_units=r.level.encounter.yaw_units;r.can_cast=r.level.encounter.can_cast;}
    return true;
}
} // namespace hpvr::quest::fluffy_level
