// HProps.Knight on the campaign rows: the armour looks around.
// Knight.uc auto state idle: IDLE2LOOKRIGHT, LOOKRIGHT for FRand()*2 s, LOOKRIGHT2IDLE,
// IDLE for FRand()*3 s, then the same to the left; armor_head_move1/2 at the start of
// each turn when Harry is within 250 UU. The rows cook the knights as still props, so the
// turning triangles are lifted out of the cooked range after loading and drawn as frames
// of the owned clips; everything else of the prop stays cooked. Lev_Tut1 keeps KnightDraw.
constexpr std::array<std::string_view,4> kKnightTurns{"idle2lookright","lookright2idle","idle2lookleft","lookleft2idle"};
constexpr unsigned kKnightTurnFrames=9;
constexpr float kKnightHearing=250*kMetersPerUnrealUnit;

struct KnightHead{
    std::int32_t reference=0;
    std::uint32_t first=0,count=0;      // frame 0 of turn 0; turns x kKnightTurnFrames frames
    std::array<float,3> at{};
    float clock=0,wait=0;               // time in the turn, then the hold after it
    unsigned turn=0;
    bool holding=true;
    std::uint32_t rng=1;
};
struct KnightHeads{std::vector<KnightHead> heads;std::uint64_t vertex_total=0;float turn_seconds=.6667F;};

inline float KnightRoll(KnightHead& k){
    k.rng^=k.rng<<13U;k.rng^=k.rng>>17U;k.rng^=k.rng<<5U;return float(k.rng>>8)*(1.0F/16777216.0F);
}
// True when a turn starts this step (PlayHeadMoveSound).
inline bool AdvanceKnightHead(KnightHead& k,float turn_seconds,float seconds){
    k.clock+=seconds;
    if(!k.holding){
        if(k.clock<turn_seconds)return false;
        k.holding=true;k.clock=0;k.wait=KnightRoll(k)*(k.turn%2?3.0F:2.0F);
        return false;
    }
    if(k.clock<k.wait)return false;
    k.holding=false;k.clock=0;k.turn=(k.turn+1)%4;
    return true;
}
inline std::pair<std::uint32_t,std::uint32_t> KnightHeadRange(const KnightHeads& heads,std::int32_t reference){
    for(const auto& k:heads.heads)if(k.reference==reference){
        const auto frame=k.holding?kKnightTurnFrames-1:std::min(kKnightTurnFrames-1,
            static_cast<unsigned>(k.clock/heads.turn_seconds*float(kKnightTurnFrames-1)+.5F));
        return {k.first+(k.turn*kKnightTurnFrames+frame)*k.count,k.count};
    }
    return {0,0};
}

// The light passes run after the split: they have to see the whole knight (the
// turning triangles still lie behind the still ones), and every head frame takes that light.
inline void JoinKnightHeads(const KnightHeads& heads,std::vector<ChallengeProp>& props,bool whole){
    for(const auto& k:heads.heads)for(auto& prop:props)if(prop.reference==k.reference)
        prop.count=whole?prop.count+k.count:prop.count-k.count;
}
inline void LightKnightHeads(const KnightHeads& heads,const std::vector<ChallengeProp>& props,std::vector<GpuVertex>& vertices){
    for(const auto& k:heads.heads)for(const auto& prop:props)if(prop.reference==k.reference){
        const std::size_t source=std::size_t(prop.first)+prop.count,total=std::size_t(k.count)*kKnightTurns.size()*kKnightTurnFrames;
        if(source+k.count>vertices.size()||k.first+total>vertices.size())continue;
        for(std::size_t i=0;i<total;++i)vertices[k.first+i].packed_light=vertices[source+i%k.count].packed_light;
    }
}

void LoadKnightHeads(KnightHeads& output,const std::filesystem::path& root,std::vector<ChallengeProp>& props,std::vector<GpuVertex>& vertices){
    output={};
    if(std::ranges::none_of(props,[](const auto& p){return p.name=="hprops.knight";}))return;
    auto package=root/"system/HProps.u";if(!std::filesystem::exists(package))package=root/"System/HProps.u";
    const auto skin=wand::load_hp1_skeletal_skin(package,152);
    const auto anim=wand::load_hp1_animation(package,1511);
    const auto mesh=wand::build_hp1_skeletal_triangle_mesh(package,152,kMetersPerUnrealUnit);
    constexpr auto ok=wand::Hp1ProfileStatus::ok;
    if(skin.status!=ok||anim.status!=ok||mesh.status!=ok||mesh.vertices.size()%3){HPVR_LOGE("[hpvr.quest.knights] status=MISSING");return;}
    // Every frame in the loader's axes (pose y, z, x), metres.
    std::vector<std::vector<std::array<float,3>>> frames;
    for(const auto name:kKnightTurns){
        const auto seq=std::ranges::find_if(anim.sequences,[&](const auto& s){return AsciiFold(s.name)==name;});
        if(seq==anim.sequences.end())return;
        const auto index=static_cast<std::size_t>(seq-anim.sequences.begin());
        const float length=anim.moves[index].track_time;
        if(name==kKnightTurns[0]&&length>.1F)output.turn_seconds=length;
        for(unsigned f=0;f<kKnightTurnFrames;++f){
            const auto pose=wand::sample_hp1_skeletal_animation(skin,anim,index,length*float(f)/float(kKnightTurnFrames-1),false);
            if(pose.status!=ok)return;
            auto& frame=frames.emplace_back();
            for(const auto& v:mesh.vertices){const auto& p=pose.points[v.point_index];
                frame.push_back({float(p.y)*kMetersPerUnrealUnit,float(p.z)*kMetersPerUnrealUnit,float(p.x)*kMetersPerUnrealUnit});}
        }
    }
    const auto& rest=frames.front();
    std::vector<std::uint32_t> still,turning;
    for(std::uint32_t t=0;t<mesh.vertices.size();t+=3){
        float moved=0;
        for(const auto& frame:frames)for(unsigned i=0;i<3;++i){
            const auto d=SubtractVector(frame[t+i],rest[t+i]);moved=std::max(moved,DotVector(d,d));}
        auto& list=moved>1e-6F?turning:still;
        for(unsigned i=0;i<3;++i)list.push_back(t+i);
    }
    std::size_t rejected=0;float worst=0;
    for(auto& prop:props)if(prop.name=="hprops.knight"){
        const auto n=mesh.vertices.size();
        if(prop.count!=n||prop.first+n>vertices.size()||turning.empty()){++rejected;continue;}
        const std::vector<GpuVertex> cooked(vertices.begin()+prop.first,vertices.begin()+prop.first+prop.count);
        // The cooked copy is rest pose x scale x yaw + origin: recover them, so the frames
        // follow whatever facing the row was cooked with.
        std::array<double,3> a{},b{};
        for(std::size_t i=0;i<n;++i)for(unsigned k=0;k<3;++k){a[k]+=rest[i][k];b[k]+=cooked[i].position[k];}
        for(unsigned k=0;k<3;++k){a[k]/=double(n);b[k]/=double(n);}
        double re=0,im=0,norm=0;
        for(std::size_t i=0;i<n;++i){
            const double x=rest[i][0]-a[0],z=rest[i][2]-a[2],u=cooked[i].position[0]-b[0],w=cooked[i].position[2]-b[2];
            re+=x*u+z*w;im+=x*w-z*u;norm+=x*x+z*z;
        }
        if(!(norm>0)){++rejected;continue;}
        re/=norm;im/=norm;
        const double scale=std::hypot(re,im);
        const auto place=[&](const std::array<float,3>& p){
            const double x=p[0]-a[0],z=p[2]-a[2];
            return std::array<float,3>{float(b[0]+re*x-im*z),float(b[1]+(p[1]-a[1])*scale),float(b[2]+im*x+re*z)};
        };
        float error=0;bool same=true;
        for(std::size_t i=0;i<n;++i){
            const auto p=place(rest[i]);
            for(unsigned k=0;k<3;++k)error=std::max(error,std::abs(p[k]-cooked[i].position[k]));
            same=same&&std::abs(cooked[i].texture_uv[0]-mesh.vertices[i].texture_uv[0])<1e-4F&&std::abs(cooked[i].texture_uv[1]-mesh.vertices[i].texture_uv[1])<1e-4F;
        }
        worst=std::max(worst,error);
        if(!same||error>.05F*float(scale)){++rejected;continue;}
        KnightHead k;k.reference=prop.reference;k.first=static_cast<std::uint32_t>(vertices.size());k.count=static_cast<std::uint32_t>(turning.size());
        k.rng=static_cast<std::uint32_t>(prop.reference)*2654435761U|1U;k.turn=3;k.wait=KnightRoll(k)*3;
        k.at=ScaleVector(AddVector(prop.minimum,prop.maximum),.5F);
        for(const auto& frame:frames)for(const auto i:turning){
            auto v=cooked[i];const auto p=place(frame[i]);std::copy(p.begin(),p.end(),v.position);vertices.push_back(v);}
        output.vertex_total+=std::uint64_t(frames.size())*turning.size();
        std::uint32_t at=prop.first;
        for(const auto* list:{&still,&turning})for(const auto i:*list)vertices[at++]=cooked[i];
        prop.count=static_cast<std::uint32_t>(still.size());
        output.heads.push_back(k);
    }
    HPVR_LOGI("[hpvr.quest.knights] status=%s knights=%zu rejected=%zu still=%zu turning=%zu error_m=%.4f",
        output.heads.empty()?"STILL":"READY",output.heads.size(),rejected,still.size(),turning.size(),worst);
}
