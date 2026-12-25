// Scene side of quest_random_frogs.h: which containers roll, and the frog pickup.
// The frog follows SpawnRepeatPickup: it borrows a cooked frog's vertices, is added when the
// container opens, and is recreated from the saved event on a restore.

// Class defaults: bronzecauldron.bRandomBean and bronzechest.bRandomBeans are True (iron, wood
// and gold chests inherit it); a mapper switches single containers off.
inline std::vector<std::int32_t> RandomBeanContainers(const wand::Hp1ActorVisualCensus& census){
    std::vector<std::int32_t> out;
    for(const auto& actor:census.actors){
        const auto cls=AsciiFold(actor.qualified_class_name);
        const bool cauldron=cls=="hprops.bronzecauldron";
        if(!cauldron&&!chest::IsChest(cls))continue;
        bool random=true;std::int32_t count=1;
        for(const auto& p:actor.serialized_properties){
            const auto key=AsciiFold(p.name);
            if(key==(cauldron?"brandombean":"brandombeans")&&p.boolean_value_serialized)random=p.boolean_value;
            if(key=="inumberofbeans"&&p.value.size()==4)std::memcpy(&count,p.value.data(),4);
        }
        if(random&&count>0)out.push_back(actor.actor_reference);
    }
    std::ranges::sort(out);return out;
}
// The bean counter leaves out the ids listed in `not_beans`; each may stand there once.
inline void CountAsFrog(std::vector<std::int32_t>& not_beans,std::int32_t source){
    const auto id=random_frogs::Pickup(source);
    if(std::ranges::find(not_beans,id)==not_beans.end())not_beans.push_back(id);
}
// Slot 0 shows either its bean or the frog.
inline bool RandomFrogHides(const ProgressSave& p,const BeanDraw& bean){
    if(!bean.source_actor)return false;
    if(bean.actor_reference==random_frogs::Pickup(bean.source_actor))return !ChallengeActivated(p,random_frogs::ChosenEvent(bean.source_actor));
    return bean.actor_reference==random_frogs::FirstSlot(bean.source_actor)&&ChallengeActivated(p,random_frogs::ChosenEvent(bean.source_actor));
}
inline bool AddRandomFrog(std::vector<BeanDraw>& beans,std::int32_t source){
    if(std::ranges::find(beans,random_frogs::Pickup(source),&BeanDraw::actor_reference)!=beans.end())return true;
    const auto slot=std::ranges::find(beans,random_frogs::FirstSlot(source),&BeanDraw::actor_reference);
    const auto model=std::ranges::find(beans,1U,&BeanDraw::kind);
    if(slot==beans.end()||slot->kind!=0||model==beans.end())return false;
    auto frog=*model;frog.actor_reference=random_frogs::Pickup(source);frog.source_actor=source;
    // The slot as cooked: a bean of this container released before a faint has moved its own.
    auto cooked=*slot;cooked.ToSpawn();
    frog.emission=cooked.emission;frog.emission_time=0;frog.emission_points=0;frog.attachment_offset={};frog.spawn_known=false;
    // generateobject: a frog leaves with twice the bean's velocity.
    frog.position=cooked.position;
    for(const unsigned axis:{0U,2U})frog.position[axis]+=cooked.position[axis]-cooked.emission[axis];
    beans.push_back(frog);return true;
}
inline std::uint32_t FrameRoll(float clock,std::int32_t source){
    auto x=std::bit_cast<std::uint32_t>(clock)^(static_cast<std::uint32_t>(source)*2654435761U);
    x^=x>>16;x*=0x45D9F3BU;x^=x>>16;return x;
}
// The container opens: true when its slot 0 became a frog.
inline bool RollRandomFrog(std::vector<BeanDraw>& beans,ProgressSave& p,const std::vector<std::int32_t>& containers,std::int32_t source,std::uint32_t roll){
    if(!std::ranges::binary_search(containers,source)||!random_frogs::RollsFrog(p.health,roll)||!AddRandomFrog(beans,source))return false;
    RememberChallengeEvent(p,random_frogs::ChosenEvent(source));return true;
}
inline void RestoreRandomFrogs(std::vector<BeanDraw>& beans,ProgressSave& p,const std::vector<std::int32_t>& containers,std::vector<std::int32_t>& not_beans){
    if(random_frogs::MigrateLegacyChosenEvents(p.activated_events,containers))HPVR_LOGI("[hpvr.quest.challenge] status=RANDOM_FROG_MIGRATED");
    for(const auto source:containers)if(ChallengeActivated(p,random_frogs::ChosenEvent(source))&&AddRandomFrog(beans,source))CountAsFrog(not_beans,source);
}
