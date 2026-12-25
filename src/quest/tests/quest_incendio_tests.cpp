#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
CollisionTriangle Tri(std::array<float,3> a,std::array<float,3> b,std::array<float,3> c){
    CollisionTriangle t;t.vertices={a,b,c};t.minimum=t.maximum=a;
    for(auto p:t.vertices)for(unsigned i=0;i<3;++i){t.minimum[i]=std::min(t.minimum[i],p[i]);t.maximum[i]=std::max(t.maximum[i],p[i]);}
    NormalizeVector(CrossVector(SubtractVector(b,a),SubtractVector(c,a)),&t.normal);return t;
}

void TestSpellTable(){
    Check(SpellClassForVulnerability(kSpellAlohomora)=="spellaloho"&&SpellClassForVulnerability(kSpellIncendio)=="spellincendio"&&
          SpellClassForVulnerability(kSpellLumos)=="spelllumas"&&SpellClassForVulnerability(kSpellWingardium)=="spelllev"&&
          SpellClassForVulnerability(kSpellFlipendo)=="spellflip","eSpellType maps to the spellTrigger.SelectSpell class names");
    for(unsigned value:{0U,3U,5U,6U,8U,9U,10U,11U,12U,14U,255U})
        Check(SpellClassForVulnerability(value).empty(),"spells without a runtime keep the zone default");
    Check(GestureSpellForClass("spellincendio")==GestureSpell::Incendio&&GestureSpellForClass("spellflip")==GestureSpell::Flipendo&&
          GestureSpellForClass("spellaloho")==GestureSpell::Alohomora&&GestureSpellForClass("spelllev")==GestureSpell::Wingardium&&
          GestureSpellForClass("spelllumas")==GestureSpell::Lumos,"zone class names select the gesture spell");
    for(const auto* cls:{"hog2.venomoustent1","hub2.spikybush","hog2.devilssnare","hog2.ventent2head","hog2.devilssnarenew"})
        Check(IsIncendioCharacterTarget(cls)&&ActorVulnerability(cls,std::nullopt)==kSpellIncendio,"Incendio plants lock on");
    Check(!IsIncendioCharacterTarget("hog2.venomoustent2")&&ActorVulnerability("hog2.venomoustent2",std::nullopt)==kSpellIncendio,
          "a VenomousTent2 head is burnt through its VenomousTent1 (bProjTarget False)");
    for(const auto* cls:{"tut1.tut1gnome","hog2.snail","hog2.doxie1","hprops.bronzecauldron","hprops.dragonbush"})
        Check(!IsIncendioCharacterTarget(cls),"gnomes, snails, doxies, cauldrons and dragon bushes ignore Incendio");
    Check(ActorVulnerability("hub2.spikybush",kSpellFlipendo)==kSpellFlipendo,"an instance eVulnerableToSpell wins");
    Check(GestureSpellForVulnerability(kSpellIncendio)==GestureSpell::Incendio&&GestureSpellForVulnerability(kSpellFlipendo)==GestureSpell::Flipendo&&
          GestureSpellForVulnerability(kSpellLumos)==GestureSpell::Lumos&&
          !GestureSpellForVulnerability(kSpellNone),"eVulnerableToSpell chooses the gesture spell");
    // Target.LockOn follows the placed actor's byte: Lev5_Snare's kids override
    // a class without a default, an override away from Incendio drops the lock,
    // and the class table still supplies bProjTarget.
    Check(IsIncendioCharacterTarget("hog2.sausagerollkidonastick",ActorVulnerability("hog2.sausagerollkidonastick",kSpellIncendio))&&
          !IsIncendioCharacterTarget("hog2.sausagerollkidonastick"),"an instance eVulnerableToSpell 2 locks on any class");
    Check(!IsIncendioCharacterTarget("hub2.spikybush",ActorVulnerability("hub2.spikybush",kSpellFlipendo))&&
          !IsIncendioCharacterTarget("hub2.spikybush",ActorVulnerability("hub2.spikybush",kSpellNone)),"an instance override away from Incendio wins");
    Check(!IsIncendioCharacterTarget("hog2.venomoustent2",ActorVulnerability("hog2.venomoustent2",kSpellIncendio)),
          "bProjTarget False still blocks the lock with an instance value");
    Check(SpellLesson(GestureSpell::Incendio)==campaign::kIncendioLesson&&campaign::kIncendioLesson==3&&
          SpellLesson(GestureSpell::Alohomora)==campaign::kAlohomoraLesson,"lesson slots stay fixed (Lumos keeps 4)");
    Check(SpellProjectileSpeedUnits(GestureSpell::Incendio)==500&&SpellProjectileSpeedUnits(GestureSpell::Flipendo)==600&&
          SpellProjectileSpeedUnits(GestureSpell::Alohomora)==270&&SpellProjectileSpeedUnits(GestureSpell::Wingardium)==270,
          "spellIncendio flies at 500 uu/s, spellFlip at 600, baseSpell speed (170 + 0.1 s of acceleration) for the others");
    Check(std::abs(SpellSpeedMetersPerSecond(GestureSpell::Incendio)-10)<.01F&&std::abs(SpellSpeedMetersPerSecond(GestureSpell::Flipendo)-12)<.01F,
          "projectile speeds in metres per second");
    std::set<std::string_view> spoken;for(std::uint64_t serial=0;serial<9;++serial)spoken.insert(SpellIncantation(GestureSpell::Incendio,serial));
    Check(spoken==std::set<std::string_view>{"Spells5","Spells5_a","Spells5_b"},
          "Incendio rotates its three owned incantations");
    // spellFlip 5, SPELLLEV 6 of Rand(7), spellAloho 3; Lumos has its own table.
    const auto lines=[](GestureSpell spell){std::set<std::string_view> out;for(std::uint64_t r=0;r<21;++r)out.insert(SpellIncantation(spell,r));return out;};
    Check(lines(GestureSpell::Flipendo).size()==5&&!lines(GestureSpell::Flipendo).contains("")&&lines(GestureSpell::Alohomora).size()==3&&
          lines(GestureSpell::Wingardium).size()==7&&SpellIncantation(GestureSpell::Wingardium,4).empty()&&SpellIncantation(GestureSpell::Lumos,1).empty(),
          "every spell rotates its own Har_inc lines");
}

void TestMapsAndGating(){
    for(unsigned id=0;id<kQuestMaps.size();++id){
        const bool expected=id==6||id==7||id==8||id==10||id==11||id==12||(id>=14&&id<=20)||id==22||id==23||id==24||id==25||id==28;  /* Lev5_fluffy, Lev5_Snare, Lev5_Final */  // Quidditch and forest rows, castle-walk rows 14-20 and the sneak rows 22/23
        Check(HasIncendioSpellProfile(id)==expected,"Incendio loads on castle walking maps from Lev2_Inc_A on");
        if(expected)Check(HasCharmsSpellProfiles(id)&&IsWalkingSpellMap(id),"Incendio maps are charms walking maps");
    }
    std::array<unsigned,8> learned{};learned[campaign::kIncendioLesson]=72;
    for(unsigned id=0;id<6;++id)Check(!HasIncendioSpellProfile(id)&&!IncendioCastable(id,learned),
        "shipped maps 0-5 never load or cast Incendio (map 5 tentacula stay hazards)");
    Check(!IncendioCastable(7,{})&&IncendioCastable(7,learned),"Incendio needs lesson_best[kIncendioLesson]");
    const auto inc_a=campaign::PerfectPriorProgress(6),inc_b=campaign::PerfectPriorProgress(7),front=campaign::PerfectPriorProgress(8);
    Check(inc_a&&inc_b&&front,"level select can seed the declared Incendio maps");
    Check(!IncendioCastable(6,inc_a->lesson_best),"Lev2_Inc_A starts before its lesson");
    Check(IncendioCastable(7,inc_b->lesson_best)&&IncendioCastable(8,front->lesson_best)&&
          inc_b->lesson_points[campaign::kIncendioLesson]==campaign::LessonPoints(4),"maps after Lev2_Inc_A start with Incendio learned");
}

void TestParticles(){
    const std::array<float,3> origin{1,1.5F,-2},direction{0,0,-1};
    const auto flip=BuildOriginalSpellParticles(origin,direction,.6F,.5F,true,31);
    const auto explicit_flip=BuildOriginalSpellParticles(origin,direction,.6F,.5F,true,31,kFlipendoSpellStyle);
    Check(flip.size()==explicit_flip.size()&&std::equal(flip.begin(),flip.end(),explicit_flip.begin(),[](const auto& a,const auto& b){
        return a.center==b.center&&a.color==b.color&&a.size==b.size&&a.rotation==b.rotation;}),"the default style is Flipendo");
    for(const float duration:{0.F,.03F,.5F,2.F,3600.F})for(const float elapsed:{0.F,.1F,.5F,.6F,1.F,2.5F,3599.F,3600.F}){
        const auto fly=BuildOriginalSpellParticles(origin,direction,elapsed,duration,false,7,kIncendioSpellStyle);
        const auto hit=BuildOriginalSpellParticles(origin,direction,elapsed,duration,true,7,kIncendioSpellStyle);
        Check(fly.size()<=128&&hit.size()<=kMaximumOriginalSpellParticles&&hit.size()>=fly.size(),"Incendio stays within the spell particle buffer");
        for(const auto& p:hit){
            for(const float v:p.center)Check(std::isfinite(v),"finite Incendio particle");
            for(const float v:p.color)Check(std::isfinite(v)&&v>=0&&v<=1,"bounded Incendio color");
            Check(std::isfinite(p.size)&&p.size>=0&&p.size<2.5F,"bounded Incendio particle size");
        }
    }
    const auto burst=BuildOriginalSpellParticles(origin,direction,.7F,.5F,true,7,kIncendioSpellStyle);
    Check(burst.size()>BuildOriginalSpellParticles(origin,direction,.7F,.5F,true,7).size(),"Incend_hit (max 100) outnumbers Flip_hit (50)");
    const auto late=BuildOriginalSpellParticles(origin,direction,1.2F,.4F,false,7,kIncendioSpellStyle);
    Check(!late.empty()&&late.back().color[2]>late.back().color[0]-.001F,"the Incendio trail fades toward its blue end colour");
    Check(BuildOriginalSpellParticles(origin,direction,4,.5F,true,0,kIncendioSpellStyle).empty(),"finished Incendio leaves no particles");
}

void TestTentacula(){
    const std::vector<CollisionTriangle> floor{Tri({-10,0,-10},{10,0,10},{10,0,-10}),Tri({-10,0,-10},{-10,0,10},{10,0,10})};
    auto plant=[](std::int32_t ref,bool head,std::string link){GroundsPlant p;p.actor=ref;p.head=head;p.link=std::move(link);
        p.start_delay=0;p.clock=0;p.extend=.2F;p.attack_time=.5F;p.mouth_distance=1;p.mouth_radius=.2F;p.idle_radius=.01F;
        p.timings[0]={.3F,1};p.affect_range=1.2F;return p;};
    auto draw=[](std::int32_t ref,std::array<float,3> at){CharacterDraw a;a.actor_reference=ref;a.enabled=true;a.base_origin=at;return a;};
    GroundsRuntime s;
    s.plants={plant(1,false,"sam"),plant(2,true,"sam"),plant(3,true,"sam"),plant(4,true,""),plant(5,false,""),plant(6,true,""),plant(7,true,"")};
    s.plants[1].event="firstburn";s.plants[2].large=true;s.plants[2].stun_time=10;s.plants[2].stun_max=15;
    std::vector<CharacterDraw> actors{draw(1,{0,0,0}),draw(2,{5,0,0}),draw(3,{-5,0,0}),draw(4,{.5F,0,0}),
        draw(5,{0,0,8}),draw(6,{.5F,0,8}),draw(7,{3,0,8})};
    const auto unburnt=SaveGrounds(s);
    Check(unburnt.starts_with("GROUNDS 2 "),"an unburnt map keeps writing the version-2 grounds bank");
    auto burn=BurnGroundsPlant(s,actors,1);
    Check(burn.plants==std::vector<std::int32_t>{2,3,1},"a linked VenomousTent1 forwards to every VT2 sharing its link name, then burns");
    Check(burn.events==std::vector<std::string>{"firstburn"}&&(burn.sound=="vt_small_ouch1"||burn.sound=="vt_small_ouch2"),
          "the first hit sends the plant Event once with an ouch cue");
    Check(s.plants[0].burnt==3&&s.plants[1].burnt==3&&s.plants[2].burnt==10&&s.plants[3].burnt==0,
          "small plants wilt for WiltTime, large ones stun for StunTime, unlinked heads are untouched");
    burn=BurnGroundsPlant(s,actors,1);
    Check(burn.events.empty()&&s.plants[0].burnt==6&&s.plants[1].burnt==6&&s.plants[2].burnt==15,
          "repeat hits accumulate to WiltTimeMax / StunTimeMax and never resend Event");
    (void)BurnGroundsPlant(s,actors,1);
    Check(s.plants[0].burnt==6&&s.plants[2].burnt==15,"wilt and stun stay capped");
    burn=BurnGroundsPlant(s,actors,5);
    Check(burn.plants==std::vector<std::int32_t>{6,5},"an unlinked VenomousTent1 burns the VT2s within fAffectVT2sInThisRange");
    Check(BurnGroundsPlant(s,actors,99).plants.empty(),"unknown actors take no plant reaction");
    burn=BurnGroundsPlant(s,actors,4);Check(burn.plants==std::vector<std::int32_t>{4},"a VenTent2Head-style head hit burns only itself");
    const auto bank=SaveGrounds(s);
    Check(bank.starts_with("GROUNDS 3 "),"burnt plants write the version-3 bank");
    GroundsRuntime restored;restored.plants={plant(1,false,"sam"),plant(2,true,"sam"),plant(3,true,"sam"),plant(4,true,""),plant(5,false,""),plant(6,true,""),plant(7,true,"")};
    restored.plants[2].large=true;restored.plants[2].stun_time=10;restored.plants[2].stun_max=15;
    auto fresh=restored;
    Check(RestoreGrounds(restored,bank)&&SaveGrounds(restored)==bank&&restored.plants[1].hit_once&&restored.plants[2].burnt==15,
          "burn state survives a checkpoint");
    Check(RestoreGrounds(fresh,unburnt)&&!fresh.plants[0].hit_once&&fresh.plants[0].burnt==0,"version-2 banks still load");
    auto tampered=bank;tampered.replace(tampered.find(" 15 "),4," 99 ");
    auto rejected=restored;Check(!RestoreGrounds(rejected,tampered),"a burn longer than the authored maximum is rejected");
    // A wilted plant neither lunges nor hurts; afterwards it attacks again.
    GroundsRuntime single;single.plants={plant(10,true,"")};single.plants[0].idle_radius=.6F;
    std::vector<CharacterDraw> one{draw(10,{0,0,0})};MapEventGraph graph;
    (void)BurnGroundsPlant(single,one,10);
    unsigned damage=0;for(unsigned f=0;f<72*2;++f)damage+=AdvanceGrounds(single,one,graph,floor,{0,.25F,1},1.F/72,false,0);
    Check(damage==0&&!single.plants[0].lunging&&single.plants[0].burnt>0,"a wilting head is harmless");
    for(unsigned f=0;f<72*3;++f)damage+=AdvanceGrounds(single,one,graph,floor,{0,.25F,1},1.F/72,false,0);
    Check(single.plants[0].burnt==0&&damage>0,"the head recovers after WiltTime and bites again");
    GroundsRuntime calm;calm.plants={plant(11,true,"")};std::vector<CharacterDraw> calm_actor{draw(11,{0,0,0})};
    Check(IdleGroundsPlant(calm,11)&&!IdleGroundsPlant(calm,99),"VenomousTent2.Trigger idles a known head");
    bool lunged=false;for(unsigned f=0;f<72*2;++f){(void)AdvanceGrounds(calm,calm_actor,graph,floor,{9,0,9},1.F/72,false,0);lunged|=calm.plants[0].lunging;}
    Check(!lunged&&SaveGrounds(calm).starts_with("GROUNDS 3 "),"an idled head never lunges and the idle state is saved");
}

void TestOwned(const std::filesystem::path& root){
    const auto map=root/"Maps/Lev2_Inc_A.unr";
    if(!std::filesystem::exists(map)){std::cout<<"owned Lev2_Inc_A: SKIPPED (not present)\n";return;}
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(map);
    Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned Lev2_Inc_A census loads");
    ChallengeRuntime challenge;
    Check(LoadChallengeMetadata(census,{},0,challenge,0,false,false,true),"owned Lev2_Inc_A event metadata loads");
    unsigned incendio=0,flip=0,aloho=0,total=0;std::string pot_event;
    for(const auto& zone:challenge.spatial)if(zone.spell){
        ++total;incendio+=zone.spell_name=="spellincendio";flip+=zone.spell_name=="spellflip";aloho+=zone.spell_name=="spellaloho";
        if(zone.spell_name=="spellincendio")pot_event=zone.event;
    }
    Check(total==20&&incendio==1&&pot_event=="greenhousevt1hit","spellTrigger0 becomes the map's one Incendio zone (GreenhouseVT1hit)");
    Check(flip+aloho+incendio==total,"every other Lev2_Inc_A spellTrigger keeps Flipendo or Alohomora");
    unsigned plants=0,bushes=0,snares=0;
    for(const auto& a:census.actors){const auto cls=AsciiFold(a.qualified_class_name);
        plants+=cls=="hog2.venomoustent1"||cls=="hog2.venomoustent2";bushes+=cls=="hub2.spikybush";snares+=cls=="hog2.devilssnare";
        if(IsIncendioCharacterTarget(cls))Check(!FindSpellReactiveClass(cls)->folded_class.empty(),"census targets are in the class table");}
    Check(plants==8&&bushes==30&&snares==5,"owned Lev2_Inc_A Incendio targets: 8 tentacula, 30 spiky bushes, 5 devil's snares");
    // Maps 0-5: the generic mapping leaves every shipped spellTrigger unchanged.
    for(unsigned id=1;id<6;++id){
        const auto* row=FindQuestMap(id);const auto shipped=hpvr::wand::inspect_hp1_actor_visuals(root/std::string(row->package_path));
        Check(shipped.status==hpvr::wand::Hp1ProfileStatus::ok,"owned shipped map census loads");
        for(const auto& a:shipped.actors){
            if(AsciiFold(a.qualified_class_name)!="hpbase.spelltrigger")continue;
            std::string name;std::optional<unsigned> type;
            for(const auto& p:a.serialized_properties){const auto key=AsciiFold(p.name);
                if(key=="spellname"&&p.text_value_serialized)name=AsciiFold(p.text_value);
                if(key=="evulnerabletospell"&&p.value.size()==1)type=p.value[0];}
            Check(name.empty()||!type||SpellClassForVulnerability(*type)==name,"shipped spellName and eVulnerableToSpell agree");
            if(name.empty()&&type)Check(SpellClassForVulnerability(*type)=="spellflip"||SpellClassForVulnerability(*type)=="spellaloho",
                "shipped enum-only spellTriggers stay Flipendo or Alohomora");
        }
    }
    // Which owned Incendio cues load as MPEG for the gameplay audio plan
    // (the frontend skips any that do not; the cast then keeps the whoosh).
    const auto table=hpvr::wand::inspect_hp1_package_link_table(root/"system/HPSounds.u");
    unsigned incantations=0,reactions=0;
    const auto loads=[&](std::string_view name){
        for(const auto& e:table.exports)if(e.qualified_class_name=="Engine.Sound"&&!e.object_path.empty()&&
            AsciiFold(e.object_path.back())==AsciiFold(std::string(name)))
            return hpvr::wand::load_hp1_mpeg_sound(root/"system/HPSounds.u",e.reference).status==hpvr::wand::Hp1ProfileStatus::ok;
        return false;};
    for(const auto name:kIncendioIncantations)incantations+=loads(name);
    for(const auto name:kIncendioReactionSounds)reactions+=loads(name);
    Check(incantations==3,"all three owned Har_inc Spells5 incantations load as MPEG");
    std::cout<<"owned Incendio cues: incantations="<<incantations<<"/3 reactions="<<reactions<<"/"<<kIncendioReactionSounds.size()<<'\n';
    // Lev5_Snare: the two SausageRollKidOnAStick instances serialize
    // eVulnerableToSpell 2 and become Incendio targets through their placed byte.
    if(const auto snare_map=root/"Maps/Lev5_Snare.unr";std::filesystem::exists(snare_map)){
        const auto snare=hpvr::wand::inspect_hp1_actor_visuals(snare_map);
        Check(snare.status==hpvr::wand::Hp1ProfileStatus::ok,"owned Lev5_Snare census loads");
        std::vector<CharacterDraw> draws;
        for(const auto& a:snare.actors)if(AsciiFold(a.qualified_class_name)=="hog2.sausagerollkidonastick"){
            CharacterDraw d;d.actor_reference=a.actor_reference;d.class_name=a.qualified_class_name;draws.push_back(d);}
        ApplyActorVulnerability(snare,draws);
        unsigned kids=0;for(const auto& d:draws){const auto cls=AsciiFold(d.class_name);
            kids+=d.vulnerability==kSpellIncendio&&IsIncendioCharacterTarget(cls,ActorVulnerability(cls,d.vulnerability));}
        Check(draws.size()==2&&kids==2,"both Lev5_Snare kids lock on from their instance eVulnerableToSpell 2");
        std::cout<<"owned Lev5_Snare: incendio kids="<<kids<<'\n';
    }else std::cout<<"owned Lev5_Snare: SKIPPED (not present)\n";
    std::cout<<"owned Lev2_Inc_A: zones="<<total<<" incendio="<<incendio<<" plants="<<plants<<" bushes="<<bushes<<'\n';
}
} // namespace

int main(int argc,char** argv){try{
    TestSpellTable();TestMapsAndGating();TestParticles();TestTentacula();
    if(argc>1)TestOwned(argv[1]);
    std::cout<<"incendio: PASS ("<<checks<<" checks)\n";return 0;
}catch(const std::exception& error){std::cerr<<"incendio: FAIL: "<<error.what()<<'\n';return 1;}}
