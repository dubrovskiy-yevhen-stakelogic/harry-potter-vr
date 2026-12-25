// Released rewards keep their place. Included inside quest_scene.cpp's private namespace.
//
// Retail saves the level with its actors, so a bean, frog or card thrown out of a chest, cauldron, vase, statue or
// SpawnThingy is at its saved Location after LoadSelectedSlot. The bank keeps where every released, not yet taken
// reward came to rest, as one last optional field. A bank without it (older saves) throws the reward again from
// the cooked slot, which gives the same spot every time.
namespace resting_rewards {
using Resting=std::map<std::int32_t,std::array<float,3>>;
inline constexpr std::string_view kMagic="RESTING1";
inline constexpr std::size_t kMaximum=1024,kBankLimit=32768;  // quest_frontend.cpp Valid(): world_state
inline bool IsRestingField(std::string_view field){return field.starts_with(kMagic)&&(field.size()==kMagic.size()||field[kMagic.size()]==' ');}
// Written only when a reward lies there, so other banks stay byte for byte what they were. `used` = the bank so far.
inline std::string RestingField(const std::vector<BeanDraw>& beans,const ProgressSave& p,std::size_t used){
    std::ostringstream out;out<<std::setprecision(9);std::size_t count=0;
    for(const auto& bean:beans){
        if(!bean.source_actor||bean.emission_points<2||count==kMaximum||!ChallengeActivated(p,bean.source_actor)||
           ChallengeCollected(p,bean.actor_reference)||RandomFrogHides(p,bean))continue;
        out<<' '<<bean.actor_reference;for(const float v:bean.position)out<<' '<<v;++count;
    }
    if(!count)return {};
    std::ostringstream field;field<<' '<<std::quoted(std::string(kMagic)+' '+std::to_string(count)+out.str());
    if(used+field.str().size()>kBankLimit)return {};  // never lose a save over it: these rewards are thrown again
    return field.str();
}
// Empty when the field is damaged: the rewards are then thrown again, the save itself is good.
inline Resting ReadResting(const std::string& field){
    std::istringstream in(field);std::string magic;std::size_t count=0;Resting out;
    if(!(in>>magic>>count)||magic!=kMagic||count>kMaximum)return {};
    for(std::size_t i=0;i<count;++i){
        std::int32_t id=0;std::array<float,3> at{};in>>id;for(auto& v:at)in>>v;
        if(!in||!std::ranges::all_of(at,[](float v){return std::isfinite(v)&&std::abs(v)<2000;})||!out.emplace(id,at).second)return {};
    }
    return out;
}
// Puts a released reward back where it lay. False when the bank does not know it.
inline bool Settle(BeanDraw& bean,const Resting& resting,const std::vector<CollisionTriangle>& collision){
    const auto at=resting.find(bean.actor_reference);if(at==resting.end())return false;
    bean.ToSpawn();
    bean.position=at->second;bean.emission_path.fill(at->second);bean.emission_points=static_cast<unsigned>(bean.emission_path.size());
    if(bean.kind==2||bean.kind==4){float floor;if(FindPropGroundBelow(collision,bean.position,&floor))bean.card_floor=floor;}
    return true;
}
}  // namespace resting_rewards
