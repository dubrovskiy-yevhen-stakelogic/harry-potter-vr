#include "hpvr/quest_lev3_intro.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <bit>
#include <map>
#include <cmath>
#include <set>
#include <sstream>
#include <stdexcept>

namespace hpvr::quest::lev3_intro {
namespace {
using charms::detail::Fold;
constexpr unsigned kMaximumLessonPoints=50;
constexpr std::string_view kSharedSceneTag="cutscene";

std::string Trim(std::string_view text){
    const auto first=text.find_first_not_of(" \t\r\n");
    if(first==std::string_view::npos)return {};
    const auto last=text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(first,last-first+1));
}
const wand::Hp1ClassDefaultProperty* Find(const wand::Hp1ActorVisual& actor,std::string_view name,std::int64_t index=-1){
    for(const auto& p:actor.serialized_properties)
        if(Fold(p.name)==Fold(name)&&(p.array_index==index||(index<=0&&p.array_index<=0)))return &p;
    return nullptr;
}
bool Boolean(const wand::Hp1ActorVisual& actor,std::string_view name,bool fallback){
    const auto* p=Find(actor,name);
    return p&&p->boolean_value_serialized?p->boolean_value:fallback;
}
std::optional<std::int64_t> Integer(const wand::Hp1ActorVisual& actor,std::string_view name){
    const auto* p=Find(actor,name);
    if(!p||p->value.empty()||p->value.size()>4)return std::nullopt;
    if(p->value.size()==1)return p->value[0];
    if(p->value.size()!=4||p->kind!=2)return std::nullopt;
    std::uint32_t bits{};
    for(unsigned i=0;i<4;++i)bits|=std::uint32_t(p->value[i])<<(i*8U);
    return static_cast<std::int32_t>(bits);
}
float Float(const wand::Hp1ClassDefaultProperty& p){
    if(p.value.size()!=4||p.kind!=4)return 0;
    std::uint32_t bits{};
    for(unsigned i=0;i<4;++i)bits|=std::uint32_t(p.value[i])<<(i*8U);
    const float value=std::bit_cast<float>(bits);
    return std::isfinite(value)?value:0;
}
std::string Text(const wand::Hp1ActorVisual& actor,std::string_view name){
    const auto* p=Find(actor,name);
    return p&&p->text_value_serialized?p->text_value:std::string{};
}
std::string ReferenceTail(const wand::Hp1ActorVisual& actor,std::string_view name){
    const auto* p=Find(actor,name);
    return p&&p->object_reference_serialized&&p->object_reference!=0&&!p->object_path.empty()?
        Fold(p->object_path.back()):std::string{};
}
std::string Tag(const wand::Hp1ActorVisual& actor){
    const auto tag=Fold(Trim(actor.tag));
    return tag=="none"?std::string{}:tag;
}
// "TRIGGER  DADA1" -> {"trigger","dada1"}; argument keeps its folded text.
std::pair<std::string,std::string> SplitCommand(std::string_view command){
    const auto text=Trim(command);
    const auto space=text.find_first_of(" \t");
    if(space==std::string::npos)return {Fold(text),{}};
    return {Fold(text.substr(0,space)),Fold(Trim(std::string_view(text).substr(space+1)))};
}
void Require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class T,class P>const T* Only(const std::vector<T>& values,P predicate,const char* message){
    const T* found=nullptr;
    for(const auto& value:values)if(predicate(value)){Require(!found,message);found=&value;}
    Require(found!=nullptr,message);
    return found;
}
} // namespace

std::string StrictLevelStem(std::string_view name){
    // Same trim/fold/".unr" rule as the shared QuestLevelStem, but a path or
    // any non-stem character rejects the name instead of being stripped.
    if(name.find_first_of("/\\")!=std::string_view::npos)return {};
    auto stem=QuestLevelStem(name);
    if(stem.empty()||stem.size()>64)return {};
    for(const char c:stem)
        if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return {};
    return stem;
}

bool ToggleMover::Trigger(){
    const bool opens=key_num==0||key_num<prev_key_num;
    prev_key_num=key_num;
    key_num=opens?1:0;
    return opens;
}

bool DispatcherLockout::Accept(double now){
    if(!std::isfinite(now))return false;
    const double length=std::max(0.0,sequence_seconds);
    if(now<busy_until&&now>=busy_until-length)return false;
    busy_until=now+length;
    return true;
}

const SceneInfo* Census::Scene(std::string_view object_name) const{
    const auto name=Fold(object_name);
    for(const auto& scene:scenes)if(scene.object_name==name)return &scene;
    return nullptr;
}
const SceneInfo* Census::SceneByTag(std::string_view tag) const{
    const auto folded=Fold(tag);
    const SceneInfo* found=nullptr;
    for(const auto& scene:scenes)if(scene.tag==folded){if(found)return nullptr;found=&scene;}
    return found;
}

Census LoadCensus(const wand::Hp1ActorVisualCensus& source){
    Census result;
    try{
        Require(source.status==wand::Hp1ProfileStatus::ok,"Lev3_Intro census unavailable");
        struct Cast{std::string scene;std::int32_t actor;};
        std::vector<Cast> casts;
        std::map<std::int32_t,std::string> classes;
        for(const auto& actor:source.actors)classes[actor.actor_reference]=Fold(actor.qualified_class_name);
        for(const auto& actor:source.actors){
            const auto name=Fold(actor.qualified_class_name);
            const auto tag=Tag(actor);
            if(name=="harrypotter.harry"){
                Require(!result.harry&&actor.location_serialized,"Duplicate or unplaced Harry pawn");
                result.harry=actor.actor_reference;
                result.harry_location={actor.location_unreal.x,actor.location_unreal.y,actor.location_unreal.z};
                result.harry_yaw=actor.rotation_units[1];
            }
            else if(name=="hpbase.spelllearntrigger"&&ReferenceTail(actor,"Spell")=="spelllumas"){
                Require(!result.lesson,"Duplicate Lumos lesson");
                result.lesson=actor.actor_reference;result.lesson_tag=tag;result.lesson_event=Fold(Trim(actor.event));
                const auto* teacher=Find(actor,"Teacher");
                Require(teacher&&teacher->object_reference_serialized&&teacher->object_reference>0,"Lumos lesson has no teacher");
                result.teacher=teacher->object_reference;
            }else if(name=="hpbase.cutscene"){
                SceneInfo scene;
                scene.actor_reference=actor.actor_reference;
                scene.object_name=Fold(actor.object_name);
                scene.tag=tag;
                scene.radius=actor.collision_radius;
                scene.level_load=Boolean(actor,"bLevelLoadStarts",false);
                scene.touch=Boolean(actor,"bTouchStarts",true);
                scene.trigger_starts=Boolean(actor,"bTriggerStarts",true);
                scene.play_once=Boolean(actor,"bPlayOnce",true);
                scene.collide=actor.collide_actors_serialized?actor.collide_actors:true;
                for(const auto& p:actor.serialized_properties){
                    const auto property=Fold(p.name);
                    if(property=="cast"&&p.object_reference_serialized&&p.object_reference>0)
                        casts.push_back({scene.object_name,p.object_reference});
                    if(!(property.size()==11&&property.starts_with("cast")&&property.ends_with("script")&&p.text_value_serialized))continue;
                    const auto [op,argument]=SplitCommand(p.text_value);
                    if(op=="trigger"&&!argument.empty()&&argument!="none")scene.triggers.push_back(argument);
                    if(op=="changelevel"){Require(scene.change_level.empty(),"Scene has two level exits");
                        scene.change_level=StrictLevelStem(argument);Require(!scene.change_level.empty(),"Malformed ChangeLevel");}
                }
                result.scenes.push_back(std::move(scene));
            }else if(name=="engine.mover"&&tag=="dada1"){
                Require(!result.door,"Duplicate DADA door");
                Require(Fold(actor.initial_state)=="triggertoggle","DADA door is not TriggerToggle");
                result.door=actor.actor_reference;
                const auto key=Integer(actor,"KeyNum").value_or(0);
                Require(key>=0&&key<=1,"DADA door key out of range");
                result.door_key_num=static_cast<std::uint8_t>(key);
            }else if(name=="engine.mover"&&tag=="enterflip"){
                Require(!result.flip_panel,"Duplicate flip panel");result.flip_panel=actor.actor_reference;
            }else if(name=="engine.musicevent"&&tag=="dada1"){
                Require(!result.door_music,"Duplicate DADA music");result.door_music=actor.actor_reference;
            }else if(name=="hpbase.spawnthingy"&&tag=="spawnwizardcard"){
                Require(!result.card_spawner,"Duplicate card spawner");
                result.card_spawner=actor.actor_reference;result.card_class=ReferenceTail(actor,"SpawnClass");
            }else if(name=="engine.trigger"&&((actor.collide_actors_serialized&&!actor.collide_actors)||!Boolean(actor,"bCollideActors",true))){
                result.inert_triggers.push_back(actor.actor_reference);
            }else if(name=="harrypotter.savepoint"&&!result.savepoint){result.savepoint=actor.actor_reference;}
            else if(name=="engine.dispatcher"&&tag=="fireplacefire"){
                Require(!result.fireplace_dispatcher,"Duplicate fireplace dispatcher");
                result.fireplace_dispatcher=actor.actor_reference;
                // Engine Dispatcher sleeps each OutDelays[i] in turn; sparse indexes stay sparse.
                for(const auto& p:actor.serialized_properties)
                    if(Fold(p.name)=="outdelays")result.fireplace_sequence_seconds+=std::clamp(Float(p),0.0F,60.0F);
            }
            if(Boolean(actor,"merchant",false)){
                Merchant merchant;
                merchant.actor_reference=actor.actor_reference;
                merchant.object_name=Fold(actor.object_name);
                merchant.sale_scene=Fold(Trim(Text(actor,"saleScene")));
                const auto price=Integer(actor,"salePrice");
                Require(price&&*price>0&&*price<=1000,"Merchant price out of range");
                merchant.price=static_cast<unsigned>(*price);
                result.merchants.push_back(std::move(merchant));
            }
        }
        Require(result.harry&&result.lesson&&result.door&&result.flip_panel&&result.card_spawner,"Lev3_Intro role missing");
        Require(classes.contains(result.teacher)&&classes[result.teacher]=="tut1.tut1quirrell","Lumos teacher is not Quirrell");
        Require(result.card_class=="wcbott","Card spawner does not spawn Bertie Bott");
        Require(!result.lesson_tag.empty()&&!result.lesson_event.empty(),"Lumos lesson chain missing");
        Require(!result.merchants.empty(),"No merchant");
        const auto casts_class=[&](const SceneInfo& scene,std::string_view class_name){
            return std::ranges::any_of(casts,[&](const Cast& c){return c.scene==scene.object_name&&classes[c.actor]==class_name;});
        };
        const auto fires=[](const SceneInfo& scene,std::string_view tag){return std::ranges::find(scene.triggers,tag)!=scene.triggers.end();};
        result.greeting=Only(result.scenes,[](const SceneInfo& s){return s.level_load;},"Need one level-load scene")->object_name;
        result.lesson_intro=Only(result.scenes,[&](const SceneInfo& s){return fires(s,result.lesson_tag);},"Need one lesson start scene")->object_name;
        const auto* exit=Only(result.scenes,[&](const SceneInfo& s){return s.tag==result.lesson_event;},"Need one lesson exit scene");
        result.exit=exit->object_name;
        Require(exit->change_level==kNextStem,"Exit scene does not travel to Lev3_Lumos");
        Require(fires(*exit,"enterflip"),"Exit scene does not open the flip panel");
        const auto sale_scene=result.merchants.front().sale_scene;
        for(const auto& merchant:result.merchants)Require(merchant.sale_scene==sale_scene,"Merchants disagree on sale scene");
        const auto* sale=Only(result.scenes,[&](const SceneInfo& s){return s.tag==sale_scene;},"Need one sale scene");
        result.card_sale=sale->object_name;
        Require(fires(*sale,"spawnwizardcard"),"Sale scene does not spawn the card");
        Require(fires(*Only(result.scenes,[&](const SceneInfo& s){return s.object_name==result.lesson_intro;},"lesson"),"dada1"),
            "Lesson scene does not close the DADA door");
        result.snape=Only(result.scenes,[&](const SceneInfo& s){return casts_class(s,"tut1.cutsnape");},"Need one Snape scene")->object_name;
        result.fireplace=Only(result.scenes,[&](const SceneInfo& s){return s.object_name!=result.card_sale&&fires(s,"fireplacefire");},
            "Need one fireplace scene")->object_name;
        result.twins=Only(result.scenes,[&](const SceneInfo& s){
            return s.object_name!=result.card_sale&&s.object_name!=result.fireplace&&casts_class(s,"tut1.tut1fred");},
            "Need one twins scene")->object_name;
        // Sellers are the merchants the sale scene actually casts (Fred0, not Fred1).
        std::erase_if(result.merchants,[&](const Merchant& m){
            return std::ranges::none_of(casts,[&](const Cast& c){return c.scene==result.card_sale&&c.actor==m.actor_reference;});
        });
        Require(result.merchants.size()==1,"Sale scene must cast exactly one merchant");
        result.valid=true;
    }catch(const std::exception& error){
        result=Census{};result.error=error.what();
    }
    return result;
}

LumosLesson ParseLumosLesson(const wand::Hp1ActorVisual& actor,const charms::Properties& defaults,
                             const charms::Properties& spell_defaults){
    LumosLesson result;
    auto& m=result.metadata;
    try{
        using namespace charms::detail;
        Require(Fold(actor.qualified_class_name)=="hpbase.spelllearntrigger"&&actor.actor_reference>0,"Invalid Lumos lesson actor");
        m.actor_reference=actor.actor_reference;
        m.properties=defaults;
        Merge(m.properties,actor.serialized_properties);
        m.spell_class=ReferenceName(m.properties,"Spell");
        Require(Fold(m.spell_class)=="spelllumas","Lesson does not teach Lumos");
        m.pattern_class=ReferenceName(spell_defaults,"Gesture");
        Require(Fold(m.pattern_class)=="lumospattern","Mismatched Lumos gesture");
        const auto* teacher=Property(m.properties,"Teacher");
        Require(teacher&&teacher->object_reference_serialized&&teacher->object_reference>0,"Missing Lumos teacher");
        m.teacher_reference=teacher->object_reference;
        m.tag=actor.tag;m.event=actor.event;
        Require(actor.tag_serialized&&actor.event_serialized&&!m.tag.empty()&&!m.event.empty(),"Missing Lumos lesson event");
        m.draw_seconds=Number(m.properties,"DrawTime");
        m.accuracy=Number(m.properties,"fAccuracy");
        Require(m.draw_seconds>0&&m.draw_seconds<=120&&m.accuracy>0&&m.accuracy<=1,"Invalid Lumos timing or accuracy");
        for(unsigned i=0;i<m.pass_marks.size();++i){
            m.pass_marks[i]=Number(m.properties,"PassMark",i);
            const float points=Number(m.properties,"iNumHousePoints",i);
            Require(m.pass_marks[i]>0&&m.pass_marks[i]<=1&&(!i||m.pass_marks[i]>=m.pass_marks[i-1])&&
                points>=0&&points<=1000&&std::floor(points)==points,"Invalid Lumos score schedule");
            m.house_points[i]=static_cast<unsigned>(points);
        }
        unsigned total=0;for(const auto points:m.house_points)total+=points;
        Require(total<=kMaximumLessonPoints,"Lumos lesson exceeds the lesson point limit");
        if(Property(m.properties,"fVGoodThreshold"))result.vgood_threshold=Number(m.properties,"fVGoodThreshold");
        if(Property(m.properties,"fVBadThreshold"))result.vbad_threshold=Number(m.properties,"fVBadThreshold");
        // SpellLearnTrigger.TeacherDrawsSpell: class'spellLumas' -> PlayAnim('Lumos').
        result.teacher_animation="Lumos";
        result.lumos=true;
        m.spell=charms::Spell::lumos;  // Spell::lumos
        m.valid=true;
    }catch(const std::exception& error){
        result=LumosLesson{};result.metadata.error=error.what();
    }
    return result;
}

LumosLesson LoadLumosLesson(const std::filesystem::path& root,const wand::Hp1ActorVisualCensus& census){
    LumosLesson result;
    try{
        using namespace charms::detail;
        Require(census.status==wand::Hp1ProfileStatus::ok,"Lev3_Intro census unavailable");
        const auto package=root/"system/HPBase.u";
        const auto table=wand::inspect_hp1_package_link_table(package);
        if(table.status!=wand::Hp1ProfileStatus::ok)throw std::runtime_error(table.error);
        const wand::Hp1ActorVisual* actor=nullptr;
        for(const auto& candidate:census.actors){
            if(Fold(candidate.qualified_class_name)!="hpbase.spelllearntrigger")continue;
            const auto* spell=Property(candidate.serialized_properties,"Spell");
            if(!spell||spell->object_path.empty()||Fold(spell->object_path.back())!="spelllumas")continue;
            Require(!actor,"Duplicate Lumos lesson");actor=&candidate;
        }
        Require(actor!=nullptr,"Missing Lumos lesson");
        result=ParseLumosLesson(*actor,Class(package,table,"SpellLearnTrigger"),Class(package,table,"spelllumas"));
        if(!result.metadata.valid)throw std::runtime_error(result.metadata.error);
        Require(std::ranges::any_of(census.actors,[&](const auto& a){return a.actor_reference==result.metadata.teacher_reference;}),
            "Lumos teacher is not in the map");
    }catch(const std::exception& error){
        result=LumosLesson{};result.metadata.error=error.what();
    }
    return result;
}

bool Flow::Bind(const Census& census){
    *this=Flow{};
    if(!census.valid)return false;
    census_=census;
    played_.assign(census_.scenes.size(),false);
    playing_.assign(census_.scenes.size(),false);
    door_={census_.door_key_num,0};
    fireplace_.sequence_seconds=census_.fireplace_sequence_seconds;
    bound_=true;
    return true;
}

std::size_t Flow::Index(std::string_view scene) const{
    const auto name=Fold(scene);
    for(std::size_t i=0;i<census_.scenes.size();++i)if(census_.scenes[i].object_name==name)return i;
    return census_.scenes.size();
}
bool Flow::Played(std::string_view scene) const{
    const auto i=Index(scene);
    return i<played_.size()&&played_[i];
}

std::vector<Command> Flow::Start(){
    if(!bound_||stage_!=Stage::arrival||Played(census_.greeting))return {};
    return {{Action::play_scene,census_.greeting}};
}

bool Flow::AllowTouch(std::string_view scene) const{
    const auto i=Index(scene);
    if(!bound_||i>=census_.scenes.size()||stage_!=Stage::exploring)return false;
    if(std::ranges::find(playing_,true)!=playing_.end())return false;
    const auto& info=census_.scenes[i];
    if(info.object_name==census_.exit||info.object_name==census_.card_sale||info.level_load)return false;
    return info.touch&&info.collide&&!(info.play_once&&played_[i]);
}

bool Flow::AllowEventStart(std::string_view scene, std::string_view tag) const{
    const auto i=Index(scene);
    if(!bound_||i>=census_.scenes.size())return false;
    const auto& info=census_.scenes[i];
    const auto folded=Fold(tag);
    if(folded.empty()||folded==kSharedSceneTag||folded!=info.tag||!info.trigger_starts)return false;
    if(census_.SceneByTag(folded)!=&info||(info.play_once&&played_[i])||playing_[i])return false;
    if(info.object_name==census_.exit)return lesson_finished_&&stage_==Stage::lesson;
    if(info.object_name==census_.card_sale)return sale_pending_;
    return stage_==Stage::exploring;
}

std::vector<Command> Flow::SceneStarted(std::string_view scene){
    const auto i=Index(scene);
    if(!bound_||i>=census_.scenes.size())return {};
    played_[i]=true;playing_[i]=true;
    const auto& name=census_.scenes[i].object_name;
    if(name==census_.lesson_intro&&stage_==Stage::exploring)stage_=Stage::lesson_intro;
    if(name==census_.exit)stage_=Stage::exit_scene;
    if(name==census_.card_sale)sale_pending_=false;
    return {};
}

std::vector<Command> Flow::SceneFinished(std::string_view scene){
    const auto i=Index(scene);
    if(!bound_||i>=census_.scenes.size())return {};
    playing_[i]=false;
    if(census_.scenes[i].object_name==census_.greeting&&stage_==Stage::arrival)stage_=Stage::exploring;
    return {};
}

std::vector<Command> Flow::ScriptTrigger(std::string_view scene, std::string_view tag, double map_seconds){
    const auto i=Index(scene);
    const auto folded=Fold(Trim(tag));
    if(!bound_||i>=census_.scenes.size()||!playing_[i]||folded.empty()||folded=="none")return {};
    const auto& name=census_.scenes[i].object_name;
    if(folded=="dada1"){
        if(name!=census_.lesson_intro)return {};
        std::vector<Command> result{{Action::toggle_door,{},census_.door,door_.Trigger()?1U:0U}};
        // MusicEvent9 is bSilence + bOnceOnly.
        if(census_.door_music&&!door_music_done_){door_music_done_=true;result.push_back({Action::music,"dada1",census_.door_music});}
        return result;
    }
    if(folded==census_.lesson_tag){
        if(name!=census_.lesson_intro||lesson_started_)return {};
        lesson_started_=lumos_granted_=true;stage_=Stage::lesson;
        return {{Action::grant_lumos,{},0,0U},{Action::start_lesson,{},census_.lesson,0U}};
    }
    if(folded=="enterflip"){
        if(name!=census_.exit)return {};
        flip_panel_open_=!flip_panel_open_;
        return {{Action::toggle_flip_panel,{},census_.flip_panel,flip_panel_open_?1U:0U}};
    }
    if(folded=="spawnwizardcard"){
        if(name!=census_.card_sale||card_awarded_)return {};
        card_awarded_=true;
        return {{Action::spawn_card,{},census_.card_spawner,kBertieBottCardId}};
    }
    if(folded=="fireplacefire"&&!fireplace_.Accept(map_seconds))return {};
    return {{Action::dispatch,folded}};
}

std::vector<Command> Flow::ScriptChangeLevel(std::string_view scene, std::string_view argument){
    const auto i=Index(scene);
    if(!bound_||i>=census_.scenes.size()||!playing_[i]||census_.scenes[i].object_name!=census_.exit)return {};
    const auto stem=StrictLevelStem(argument);
    if(stem.empty()||stem!=census_.scenes[i].change_level||!lesson_finished_||travel_requested_)return {};
    travel_requested_=true;stage_=Stage::travel;
    return {{Action::request_travel,stem}};
}

std::vector<Command> Flow::LessonFinished(unsigned points){
    if(!bound_||!lesson_started_||lesson_finished_||stage_!=Stage::lesson)return {};
    lesson_finished_=true;lesson_points_=std::min(points,kMaximumLessonPoints);
    // TriggerNext(Event): the lesson Event names exactly one scene (validated).
    if(!AllowEventStart(census_.exit,census_.lesson_event))return {};
    return {{Action::play_scene,census_.exit}};
}

std::vector<Command> Flow::Sale(std::int32_t merchant, unsigned beans){
    if(!bound_||stage_!=Stage::exploring||card_awarded_||sale_pending_)return {};
    if(std::ranges::find(playing_,true)!=playing_.end())return {};
    const auto found=std::ranges::find_if(census_.merchants,[&](const Merchant& m){return m.actor_reference==merchant;});
    if(found==census_.merchants.end()||beans<found->price)return {};
    sale_pending_=true;
    return {{Action::take_beans,{},merchant,found->price},{Action::play_scene,census_.card_sale}};
}

std::string Flow::Serialize() const{
    std::ostringstream out;
    out<<"LEV3_INTRO 1 "<<static_cast<unsigned>(stage_)<<' ';
    for(const bool played:played_)out<<(played?'1':'0');
    out<<' '<<unsigned(door_.key_num)<<' '<<unsigned(door_.prev_key_num)<<' '<<flip_panel_open_<<' '<<card_awarded_
       <<' '<<door_music_done_<<' '<<lumos_granted_<<' '<<lesson_started_<<' '<<lesson_finished_<<' '<<lesson_points_;
    return out.str();
}

bool Flow::Restore(std::string_view state){
    if(!bound_||state.size()>512)return false;
    std::istringstream in{std::string(state)};
    std::string magic,mask;unsigned version{},stage{},key{},prev{},points{};
    bool flip{},card{},music{},lumos{},started{},finished{};
    if(!(in>>magic>>version>>stage>>mask>>key>>prev>>flip>>card>>music>>lumos>>started>>finished>>points))return false;
    std::string rest;if(in>>rest)return false;
    // Checkpoints are taken outside cutscenes and the lesson: arrival or exploring only.
    if(magic!="LEV3_INTRO"||version!=1||stage>static_cast<unsigned>(Stage::exploring))return false;
    if(mask.size()!=played_.size()||std::ranges::any_of(mask,[](char c){return c!='0'&&c!='1';}))return false;
    if(key>1||prev>1||started||finished||lumos||flip||points)return false;
    Flow restored=*this;
    for(std::size_t i=0;i<mask.size();++i){restored.played_[i]=mask[i]=='1';restored.playing_[i]=false;}
    const auto played=[&](const std::string& name){return restored.played_[restored.Index(name)];};
    if(played(census_.lesson_intro)||played(census_.exit))return false;
    if((stage==static_cast<unsigned>(Stage::exploring))!=played(census_.greeting))return false;
    if(card!=played(census_.card_sale))return false;
    // The door only moves in the lesson scene, which a valid checkpoint has not played.
    if(key!=census_.door_key_num||prev!=0||music)return false;
    restored.stage_=static_cast<Stage>(stage);
    restored.door_={static_cast<std::uint8_t>(key),static_cast<std::uint8_t>(prev)};
    restored.card_awarded_=card;restored.sale_pending_=false;restored.fireplace_.busy_until=-1;
    *this=std::move(restored);
    return true;
}

} // namespace hpvr::quest::lev3_intro
