// Engine.TriggerWind on the torches (maps 17 and 18). Only TorchFire02 instances with
// WindModifier > 0 answer: 3 on Lev3_Dungeon, 7 on Lev3_DungeonB. WindSource is LD_Plane by
// default (parallel, along the actor's Rotation), world radius WindRadius squared. ASSUMED
// (ParticleFX's native tick is not decoded): GetWind() x WindModifier accelerates the particle,
// with a linear falloff to the radius.
struct TorchWind{
    struct Gust{std::int32_t wind=0;std::array<float,3> push{};};  // m/s2 at full strength
    std::size_t flame=0;std::vector<Gust> gusts;
};

std::vector<TorchWind> LoadTorchWinds(const wand::Hp1ActorVisualCensus& census,const std::vector<FlameEmitter>& flames,
    const hpvr_hp1_player_start_report& start,float yaw){
    const auto number=[](const wand::Hp1ActorVisual& a,std::string_view name,float fallback){
        for(const auto& p:a.serialized_properties)if(AsciiFold(p.name)==name){
            if(p.kind==1&&p.value.size()==1)return float(p.value[0]);  // byte
            if(p.kind==4&&p.value.size()==4){float v;std::memcpy(&v,p.value.data(),4);return std::isfinite(v)?v:fallback;}
        }
        return fallback;
    };
    std::vector<TorchWind> out;
    particle_fx::Frame frame;frame.yaw=yaw;frame.meters_per_unit=kMetersPerUnrealUnit;
    for(const auto& torch:census.actors){
        if(AsciiFold(torch.qualified_class_name)!="hpparticle.torchfire02")continue;
        const float modifier=std::clamp(number(torch,"windmodifier",0),0.F,4.F);
        if(modifier<=0)continue;
        const auto at=ActorLocalPosition(torch,start,yaw);
        const auto flame=std::ranges::find_if(flames,[&](const auto& f){
            const auto d=SubtractVector(f.position,at);return f.scale>=.5F&&DotVector(d,d)<.01F;});
        if(flame==flames.end())continue;
        TorchWind entry;entry.flame=std::size_t(flame-flames.begin());
        for(const auto& wind:census.actors){
            if(AsciiFold(wind.qualified_class_name)!="engine.triggerwind")continue;
            const float speed=std::clamp(number(wind,"windspeed",256),-1000.F,1000.F),root=number(wind,"windradius",32),radius=root*root;
            const float distance=std::hypot(float(torch.location_unreal.x-wind.location_unreal.x),
                float(torch.location_unreal.y-wind.location_unreal.y),float(torch.location_unreal.z-wind.location_unreal.z));
            if(distance>=radius)continue;
            const float angle=float(wind.rotation_units[1])*kTau/65536,pitch=float(wind.rotation_units[0])*kTau/65536;
            const float push=speed*modifier*(1-distance/radius);
            entry.gusts.push_back({wind.actor_reference,particle_fx::ToLocalVector(frame,
                {std::cos(angle)*std::cos(pitch)*push,std::sin(angle)*std::cos(pitch)*push,std::sin(pitch)*push})});
        }
        if(!entry.gusts.empty())out.push_back(std::move(entry));
    }
    return out;
}

// `strength`: 0..1 of a TriggerWind, from the map's own runtime.
template<class Strength>
void BlowTorches(const std::vector<TorchWind>& torches,std::vector<FlameEmitter>& flames,Strength&& strength){
    for(const auto& torch:torches)if(torch.flame<flames.size()){
        std::array<float,3> push{};
        for(const auto& gust:torch.gusts)push=AddVector(push,ScaleVector(gust.push,std::clamp(strength(gust.wind),0.F,1.F)));
        flames[torch.flame].wind=push;
    }
}
