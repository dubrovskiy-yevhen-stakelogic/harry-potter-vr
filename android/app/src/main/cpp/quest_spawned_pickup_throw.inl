// Retail SpawnThingy throws. Included inside quest_scene.cpp's private namespace, after
// quest_challenge_scene.inl (ChallengeProp, BeanDraw, PrepareChallengeBeanEmission).
//
// Retail (HPBase.SpawnThingy.Trigger, HProps.Jellybean, HProps.WizzardCardIcon, UE1 PHYS_Falling):
// - SpawnThingy spawns SpawnClass at its own Location. Only a Jellybean with bDirectional gets a velocity:
//   (96 - 32 + Rand(64), 0, 40) >> Rotation, times fVelocityModifier (64..127 uu/s along the spawner yaw, 40 up).
// - Jellybean.Spawned and WizzardCardIcon.Spawned set PHYS_Falling; every other spawned pickup drops from rest.
// - Both have bCollideWorld and bBounce; HitWall halves the velocity and mirrors it by the hit normal.
// - Neither sets bBlockActors (Actor default False). UE1 AActor::IsBlockedBy blocks two non-brush actors only when
//   both have bBlockActors, so a thrown bean is never stopped by a decoration (the DragonStatue's 100 uu cylinder,
//   a tree, a bush, a statue mesh): it collides with the level BSP and the movers only.
// A sweep against statue and tree meshes would leave beans on map 5's DragonStatue2 and push the WCAgrippa card
// into the hedge. So a SpawnThingy pickup flies the retail throw: launch velocity as above, zone gravity -950
// uu/s^2, 120 Hz steps against the BSP triangles and the movers, Jellybean.HitWall bounces, rest on a walkable
// floor. The Rand(64) draw is fixed per pickup id, so a checkpoint restore throws it to the same spot.
// Desk bench `frogroll force` (PCVR developer builds only): the container's dice come up 0, the frog
// outcome. random_frogs::RollsFrog still applies the retail law (no frog at full health); `health <n>` sets it.
#if defined(HPVR_DEVELOPER_MAPS)&&defined(HPVR_PCVR)
inline bool g_bench_force_frog_roll=false;
inline std::uint32_t BenchFrogDice(std::uint32_t roll){return g_bench_force_frog_roll?0U:roll;}
#else
constexpr std::uint32_t BenchFrogDice(std::uint32_t roll){return roll;}
#endif
struct RetailSpawnThrows {
    std::vector<spawn_visuals::Spawner> spawners;  // bean and card SpawnThingy of the row
    std::size_t bsp_triangles=0;                    // collision_triangles[0, bsp_triangles) is the level BSP
    float source_yaw=0;                             // PlayerStart yaw of the scene frame
    bool enabled=false;
};
inline std::size_t CountBspCollisionTriangles(const std::vector<GpuVertex>& vertices,std::uint32_t map_vertices){
    // Same filter as BuildCollisionTriangles: solid polygons with a non-degenerate normal.
    if(map_vertices==0||map_vertices>vertices.size()||map_vertices%3!=0)return 0;
    std::size_t count=0;
    for(std::size_t i=0;i<map_vertices;i+=3){
        const GpuVertex* v=vertices.data()+i;
        if((v[0].polygon_flags&kPolyNotSolid)!=0U)continue;
        const std::array<float,3> a{v[1].position[0]-v[0].position[0],v[1].position[1]-v[0].position[1],v[1].position[2]-v[0].position[2]};
        const std::array<float,3> b{v[2].position[0]-v[0].position[0],v[2].position[1]-v[0].position[1],v[2].position[2]-v[0].position[2]};
        std::array<float,3> n{};
        if(NormalizeVector({a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]},&n))++count;
    }
    return count;
}
inline RetailSpawnThrows LoadRetailSpawnThrows(const wand::Hp1ActorVisualCensus& census,const std::vector<GpuVertex>& vertices,
    std::uint32_t map_vertices,float source_yaw,bool enabled){
    RetailSpawnThrows t;
    if(!enabled)return t;
    for(auto& s:spawn_visuals::LoadSpawners(census))
        if(s.kind==spawn_visuals::SpawnKind::bean||s.kind==spawn_visuals::SpawnKind::card)t.spawners.push_back(std::move(s));
    t.bsp_triangles=CountBspCollisionTriangles(vertices,map_vertices);
    t.source_yaw=source_yaw;
    t.enabled=!t.spawners.empty()&&t.bsp_triangles>0;
    return t;
}
// The SpawnThingy a pickup belongs to: its source_actor, or the spawner of a repeat pickup id.
inline std::int32_t RetailSpawnerOf(const BeanDraw& bean){
    if(bean.source_actor>=chest::kSpawnedPickupBase)return (bean.source_actor-chest::kSpawnedPickupBase)%chest::kSpawnRepeatStride;
    return bean.source_actor;
}
// Rand(64) of this pickup: fixed per id (a restore lands it where it fell).
inline unsigned RetailThrowRandom(std::int32_t id){
    auto n=static_cast<std::uint32_t>(id)*2654435761U;n^=n>>15U;n*=2246822519U;n^=n>>13U;
    return n%64U;
}
constexpr float kRetailThrowMinSeconds=.1F;  // the emission clock's floor (quest_challenge_runtime.inl)
struct RetailThrowFlight {
    std::vector<std::array<float,3>> samples;  // 120 Hz, bean centre, scene metres
    float seconds=0;
    unsigned bounces=0;
    bool rested=false;
};
// Point-in-triangle by barycentric coordinates, `slack` metres of tolerance along the edges.
inline bool RetailThrowInside(const CollisionTriangle& t,const std::array<float,3>& p,float slack){
    const auto e0=SubtractVector(t.vertices[1],t.vertices[0]),e1=SubtractVector(t.vertices[2],t.vertices[0]),q=SubtractVector(p,t.vertices[0]);
    const float d00=DotVector(e0,e0),d01=DotVector(e0,e1),d11=DotVector(e1,e1),d20=DotVector(q,e0),d21=DotVector(q,e1);
    const float den=d00*d11-d01*d01;
    if(!(std::abs(den)>1e-12F))return false;
    const float v=(d11*d20-d01*d21)/den,w=(d00*d21-d01*d20)/den,u=1-v-w;
    const float scale=std::sqrt(std::max(d00,d11));
    const float e=scale>1e-6F?slack/scale:0;
    return u>=-e&&v>=-e&&w>=-e;
}
// UE1 PHYS_Falling with bBounce from `start` at `velocity` (scene m, m/s). `radius` is the pickup's
// collision extent (a bean rests at the port's .18 m bean height; a card at 30 uu: WizzardCardIcon serializes no
// collision size and inherits HPBase.baseProps CollisionRadius = CollisionHeight = 30).
inline bool SimulateRetailThrow(const std::vector<CollisionTriangle>& collision,std::size_t bsp,std::size_t movers_first,
    const std::array<float,3>& start,std::array<float,3> v,float radius,RetailThrowFlight& out){
    constexpr float kStep=1.0F/120.0F,kGravity=-950.0F*kMetersPerUnrealUnit,kRestSpeed=20.0F*kMetersPerUnrealUnit;
    constexpr int kSteps=360;  // 3 s
    out={};
    if(!std::isfinite(start[0])||!std::isfinite(start[1])||!std::isfinite(start[2]))return false;
    bsp=std::min(bsp,collision.size());movers_first=std::clamp(movers_first,bsp,collision.size());
    const float reach=std::hypot(v[0],v[2])*3.0F+radius+.5F;
    std::vector<const CollisionTriangle*> near;
    const auto consider=[&](const CollisionTriangle& t){
        if(t.maximum[0]<start[0]-reach||t.minimum[0]>start[0]+reach||t.maximum[2]<start[2]-reach||t.minimum[2]>start[2]+reach)return;
        if(t.minimum[1]>start[1]+1.0F+radius||t.maximum[1]<start[1]-40.0F)return;
        near.push_back(&t);
    };
    for(const auto& t:collision::NearCapsule(collision,start,reach))
        if(const auto i=static_cast<std::size_t>(&t-collision.data());i<bsp||i>=movers_first)consider(t);
    // UE1 Spawn fits a bCollideWorld actor's cylinder in the level: a pickup whose extent reaches into the floor
    // under its Location (WCGriffindor's SpawnThingy0 on map 5 is 17 uu over the floor, the card is 30 uu) starts
    // on top of that floor.
    auto p=start;
    {
        float floor=-std::numeric_limits<float>::infinity();
        for(const auto* t:near){
            if(std::abs(t->normal[1])<kWalkableNormalY)continue;
            float h=0;
            if(CollisionTriangleHeightAtXZ(*t,p[0],p[2],&h)&&h<=p[1]+.05F&&h>p[1]-radius)floor=std::max(floor,h);
        }
        if(std::isfinite(floor))p[1]=floor+radius+.002F;
    }
    out.samples.push_back(p);
    for(int step=0;step<kSteps&&!out.rested;++step){
        v[1]+=kGravity*kStep;
        const auto next=AddVector(p,ScaleVector(v,kStep));
        std::array<float,3> low{},high{};
        for(unsigned a=0;a<3;++a){low[a]=std::min(p[a],next[a])-radius;high[a]=std::max(p[a],next[a])+radius;}
        float best=2;std::array<float,3> normal{};
        for(const auto* t:near){
            bool overlap=true;
            for(unsigned a=0;a<3;++a)if(t->maximum[a]<low[a]||t->minimum[a]>high[a])overlap=false;
            if(!overlap)continue;
            auto n=t->normal;float d0=DotVector(SubtractVector(p,t->vertices[0]),n);
            if(d0<0){n=ScaleVector(n,-1);d0=-d0;}  // either face: walls, floors and ceilings alike
            d0-=radius;
            const float d1=DotVector(SubtractVector(next,t->vertices[0]),n)-radius;
            if(d0<-.02F||d1>=0||!(d0>d1))continue;  // already inside the shell (started in it), or moving away
            const float f=std::max(0.0F,d0/(d0-d1));
            if(f>=best)continue;
            const auto contact=SubtractVector(AddVector(p,ScaleVector(SubtractVector(next,p),f)),ScaleVector(n,radius));
            if(!RetailThrowInside(*t,contact,.01F))continue;
            best=f;normal=n;
        }
        if(best<=1){
            p=AddVector(AddVector(p,ScaleVector(SubtractVector(next,p),best)),ScaleVector(normal,.002F));
            const float into=DotVector(v,normal);
            if(into<0){
                // Jellybean.HitWall: Velocity *= 0.5; Velocity = MirrorVectorByNormal(Velocity, HitNormal).
                v=ScaleVector(SubtractVector(v,ScaleVector(normal,2*into)),.5F);
                ++out.bounces;
                if(normal[1]>=kWalkableNormalY&&std::abs(v[1])<kRestSpeed)out.rested=true;
            }
        }else p=next;
        out.seconds+=kStep;out.samples.push_back(p);
        if(p[1]<start[1]-40.0F)return false;
    }
    if(!out.rested){
        // Still bouncing after 3 s (a slope or a pocket): settle on the walkable floor straight under it.
        float floor=-std::numeric_limits<float>::infinity();
        for(const auto* t:near){
            if(std::abs(t->normal[1])<kWalkableNormalY)continue;
            float h=0;
            if(CollisionTriangleHeightAtXZ(*t,p[0],p[2],&h)&&h<=p[1]+.05F&&h>=p[1]-1.5F)floor=std::max(floor,h);
        }
        if(!std::isfinite(floor))return false;
        p[1]=floor+radius;out.samples.push_back(p);out.rested=true;
    }
    return true;
}
// Throws a SpawnThingy pickup as retail does. False when the pickup is not a SpawnThingy bean or card
// (chests, vases, cauldrons, statues' own rewards, frogs keep PrepareChallengeBeanEmission).
inline bool ThrowSpawnedPickup(BeanDraw& bean,const RetailSpawnThrows& throws,const std::vector<CollisionTriangle>& collision,
    std::size_t movers_first,RetailThrowFlight* flight_out=nullptr){
    if(!throws.enabled||!bean.source_actor||bean.kind==1||bean.kind==3)return false;
    bean.ToSpawn();
    const auto spawner_ref=RetailSpawnerOf(bean);
    const auto spawner=std::ranges::find(throws.spawners,spawner_ref,&spawn_visuals::Spawner::actor);
    if(spawner==throws.spawners.end())return false;
    const bool card=spawner->kind==spawn_visuals::SpawnKind::card;
    if(card!=(bean.kind==2||bean.kind==4))return false;
    std::array<float,3> velocity{};
    if(!card&&spawner->directional){
        const auto u=inc_b::SpawnThingyBeanVelocity(spawner->rotation,RetailThrowRandom(bean.actor_reference),spawner->velocity_modifier);
        velocity=RotateYaw({u[1]*kMetersPerUnrealUnit,u[2]*kMetersPerUnrealUnit,-u[0]*kMetersPerUnrealUnit},throws.source_yaw);
    }
    // The cook keeps the spawner Location in bean.emission until the first emission, which rewrites it
    // with the path start; a retail throw starts there too, so repeated calls stay the same.
    const float radius=card?spawn_visuals::kCardCollisionRadius*kMetersPerUnrealUnit:.18F;
    RetailThrowFlight flight;
    if(!SimulateRetailThrow(collision,throws.bsp_triangles,movers_first,bean.emission,velocity,radius,flight)||flight.samples.size()<2)return false;
    // The 17-point emission path spans the whole retail flight and plays over its real time (emission_seconds;
    // the runtime advances emission_time by step/emission_seconds), so a 2.3 s DragonStatue2 throw takes 2.3 s.
    const float span=std::max(kRetailThrowMinSeconds,flight.seconds);
    for(std::size_t i=0;i<bean.emission_path.size();++i){
        const float time=span*float(i)/float(bean.emission_path.size()-1);
        const float sample=std::min(float(flight.samples.size()-1),time*120.0F);
        const auto j=std::min(flight.samples.size()-1,static_cast<std::size_t>(sample));
        const auto k=std::min(flight.samples.size()-1,j+1);
        bean.emission_path[i]=props::Lerp(flight.samples[j],flight.samples[k],sample-float(j));
    }
    bean.emission_path.back()=flight.samples.back();
    bean.emission_points=static_cast<unsigned>(bean.emission_path.size());
    bean.emission=bean.emission_path.front();bean.position=bean.emission_path.back();
    bean.emission_seconds=span;
    if(card){float floor;if(FindPropGroundBelow(collision,bean.position,&floor))bean.card_floor=floor;}
    if(flight_out)*flight_out=std::move(flight);
    return true;
}
// Runtime entry (trigger, repeat and checkpoint restore): one log line per throw.
template<class SceneState>
bool ThrowRetailSpawnerPickup(SceneState& s,BeanDraw& bean){
    RetailThrowFlight flight;
    const auto start=bean.emission;
    if(!ThrowSpawnedPickup(bean,s.spawn_throws,s.collision_triangles,s.challenge.collision_base,&flight))return false;
    HPVR_LOGI("[hpvr.quest.challenge] status=RETAIL_THROW pickup=%d spawner=%d rand=%u start=%.2f,%.2f,%.2f rest=%.2f,%.2f,%.2f seconds=%.2f bounces=%u",
        bean.actor_reference,RetailSpawnerOf(bean),RetailThrowRandom(bean.actor_reference),start[0],start[1],start[2],
        bean.position[0],bean.position[1],bean.position[2],flight.seconds,flight.bounces);
    return true;
}
