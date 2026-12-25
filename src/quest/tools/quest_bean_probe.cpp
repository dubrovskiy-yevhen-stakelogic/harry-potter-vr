// Developer probe, not a test: where do a cooked map's released pickups land?
// quest_bean_probe <data/HP root> <map-N.hpvc> <map> <ax> <ay> <az> [source refs...]
// The approach point is Harry's capsule centre in scene metres (bench body_m + capsule half height).
#define HPVR_QUEST_CPU_ONLY
#define HPVR_BEAN_PROBE_DEBUG
#include <iostream>
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <iostream>
using namespace hpvr::quest;
int main(int argc,char** argv){
    if(argc<7){std::cerr<<"usage: root cache map ax ay az [sources]\n";return 2;}
    const std::filesystem::path root(argv[1]);const auto map=static_cast<unsigned>(std::stoul(argv[3]));
    cache::Reader reader(argv[2],map,cache::ComputeSourceFingerprint(root,map));
    auto geometry=ReadPreparedGeometry(reader,prepared_codec::kMaxFrontendVertexReserve+kPreparedGnomeVertexReserve);reader.Finish();
    const std::array<float,3> approach{std::stof(argv[4]),std::stof(argv[5]),std::stof(argv[6])};
    std::vector<std::int32_t> wanted;for(int i=7;i<argc;++i)wanted.push_back(std::stoi(argv[i]));
    const auto print=[](const std::array<float,3>& p){std::ostringstream o;o<<std::fixed<<std::setprecision(3)<<p[0]<<','<<p[1]<<','<<p[2];return o.str();};
    if(std::getenv("PROBE_PROPS"))for(const auto& prop:geometry.challenge_props)
        std::cout<<"PROP ref="<<prop.reference<<" name="<<prop.name<<" box="<<print(prop.minimum)<<".."<<print(prop.maximum)<<'\n';
    std::cout<<"COLLISION triangles="<<geometry.collision.size()<<" bsp="<<BuildCollisionTriangles(geometry.vertices,geometry.map_vertices).size()<<'\n';
    if(const char* ring=std::getenv("PROBE_RING")){  // "x,y,z": floors round a point at 0.6..2.0 m
        std::array<float,3> c{};std::sscanf(ring,"%f,%f,%f",&c[0],&c[1],&c[2]);
        for(float r:{.6F,.9F,1.2F,1.5F,2.0F}){std::cout<<"RING r="<<r;
            for(int k=0;k<8;++k){const float a=k*kTau/8;float f=0;
                const bool ok=FindPropGroundBelow(geometry.collision,{c[0]+r*std::sin(a),c[1],c[2]-r*std::cos(a)},&f);
                std::cout<<' '<<(ok?f:-99.F);}
            std::cout<<'\n';}
    }
    if(const char* mode=std::getenv("PROBE_THROW")){
        // Retail SpawnThingy throws: every bean/card SpawnThingy pickup of the row, old landing (cooked
        // sweep, no approach) against the retail throw for Rand(64) = 0, 21, 42, 63 and the pickup's own draw.
        const auto* descriptor=FindQuestMap(map);
        const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/descriptor->package_path);
        (void)mode;
        hpvr_hp1_player_start_report start{};
        const auto package=(root/descriptor->package_path).string();
        (void)hpvr_hp1_load_player_start_utf8(package.c_str(),kMetersPerUnrealUnit,0,&start);
        const float yaw=static_cast<float>(start.rotation_units[1])*kTau/65536.0F;
        auto throws=LoadRetailSpawnThrows(census,geometry.vertices,geometry.map_vertices,yaw,true);
        const auto bsp=BuildCollisionTriangles(geometry.vertices,geometry.map_vertices);
        bool prefix=bsp.size()==throws.bsp_triangles&&bsp.size()<=geometry.collision.size();
        for(std::size_t i=0;prefix&&i<bsp.size();++i)prefix=bsp[i].vertices==geometry.collision[i].vertices;
        std::cout<<"THROW_SETUP map="<<map<<" spawners="<<throws.spawners.size()<<" bsp="<<throws.bsp_triangles<<" collision="<<geometry.collision.size()
                 <<" bsp_prefix="<<(prefix?"OK":"MISMATCH")<<'\n';
        const auto floor_of=[&](const std::array<float,3>& p){float f=0;return FindPropGroundBelow(geometry.collision,AddVector(p,{0,.05F,0}),&f)?std::optional<float>(f):std::nullopt;};
        for(const auto& original:geometry.beans){
            if(!original.source_actor||original.source_actor==random_frogs::kModel)continue;
            const auto ref=RetailSpawnerOf(original);
            const auto sp=std::ranges::find(throws.spawners,ref,&spawn_visuals::Spawner::actor);
            if(sp==throws.spawners.end())continue;
            if(!wanted.empty()&&std::ranges::find(wanted,ref)==wanted.end())continue;
            auto old=original;PrepareChallengeBeanEmission(old,BeanSpawnerSource(old,geometry.challenge_props),geometry.collision,nullptr);
            const auto of=floor_of(old.position);
            std::cout<<"THROW map="<<map<<" spawner="<<ref<<" pickup="<<original.actor_reference<<" kind="<<original.kind<<" class="<<sp->spawn_class
                     <<" directional="<<sp->directional<<" yaw="<<sp->rotation[1]<<" start="<<print(original.emission)
                     <<" old="<<print(old.position)<<" old_gap="<<(of?old.position[1]-*of:-99.F);
            for(int r:{-1,0,21,42,63}){
                auto b=original;
                // r<0: the pickup's own Rand(64); otherwise force the draw by searching an id with that value.
                RetailThrowFlight flight;bool ok;
                if(r<0)ok=ThrowSpawnedPickup(b,throws,geometry.collision,geometry.collision.size(),&flight);
                else{
                    const auto& t2=throws;
                    std::int32_t id=b.actor_reference;for(int k=0;k<100000&&RetailThrowRandom(id)!=unsigned(r);++k)++id;
                    b.actor_reference=id;ok=ThrowSpawnedPickup(b,t2,geometry.collision,geometry.collision.size(),&flight);
                }
                const auto f=floor_of(b.position);
                std::cout<<" | r"<<(r<0?std::string("own=")+std::to_string(RetailThrowRandom(original.actor_reference)):std::to_string(r))<<(ok?"":" FAIL")
                         <<" rest="<<print(b.position)<<" gap="<<(f?b.position[1]-*f:-99.F)<<" s="<<flight.seconds<<" b="<<flight.bounces;
            }
            std::cout<<'\n';
        }
        return 0;
    }
    for(auto bean:geometry.beans){
        if(!bean.source_actor||bean.source_actor==random_frogs::kModel)continue;
        const auto spawner=bean.actor_reference>=chest::kSpawnedPickupBase?(bean.actor_reference-chest::kSpawnedPickupBase)%chest::kSpawnRepeatStride:0;
        if(!wanted.empty()&&std::ranges::find(wanted,bean.source_actor)==wanted.end()&&std::ranges::find(wanted,spawner)==wanted.end())continue;
        const auto prop=std::ranges::find(geometry.challenge_props,bean.source_actor,&ChallengeProp::reference);
        const auto source=prop!=geometry.challenge_props.end()?*prop:BeanSpawnerSource(bean,geometry.challenge_props);
        std::cout<<"BEAN ref="<<bean.actor_reference<<" source="<<bean.source_actor<<" prop="<<(source.name.empty()?"-":source.name)
                 <<" box="<<print(source.minimum)<<".."<<print(source.maximum)<<" cooked_emission="<<print(bean.emission)<<" cooked_landing="<<print(bean.position)<<'\n';
        {
            std::cout<<"  RAYS";
            for(const auto& d:std::array<std::array<float,3>,6>{{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}}})
                std::cout<<' '<<BasicRayDistance(geometry.collision,bean.emission,d);
            std::cout<<'\n';
        }
        if(std::getenv("PROBE_TRIS"))
        {   // collision triangles touching a 0.25 m box round the anchor
            const auto at=bean.emission;
            for(const auto& t:geometry.collision){
                bool near=true;for(unsigned a=0;a<3;++a)if(t.maximum[a]<at[a]-.25F||t.minimum[a]>at[a]+.25F)near=false;
                if(near)std::cout<<"  TRI n="<<print(t.normal)<<" v0="<<print(t.vertices[0])<<" v1="<<print(t.vertices[1])<<" v2="<<print(t.vertices[2])<<'\n';
            }
        }
        for(const bool with:{false,true}){
            auto copy=bean;PrepareChallengeBeanEmission(copy,source,geometry.collision,with?&approach:nullptr);
            float floor=0;const bool has=FindPropGroundBelow(geometry.collision,AddVector(copy.position,{0,.05F,0}),&floor);
            std::cout<<"  "<<(with?"approach":"restore ")<<" start="<<print(copy.emission_path.front())<<" end="<<print(copy.position)
                     <<" floor="<<(has?std::to_string(floor):"NONE")<<" gap="<<(has?copy.position[1]-floor:-1)<<" path=";
            for(const auto& point:copy.emission_path)std::cout<<print(point)<<' ';
            std::cout<<'\n';
        }
    }
}
