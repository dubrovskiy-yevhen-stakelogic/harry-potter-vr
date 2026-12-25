// Bench-only `floors x z [x z ...]` (PCVR developer builds, like quest_bench_probes.inl):
// every walkable collision surface at each scene XZ (body-frame metres, Y up), whether it is a mover
// brush (ref) or the world, the mountable (PolyFlags 0x1000) walls within 1 m, and the BSP zone
// (lethal / pain) half a metre above each surface. `v` marks a face that points down (an underside).
void QuestScene::BenchFloors(const std::vector<std::array<float,2>>& points){
    auto& s=*state_;auto& c=s.challenge;
    for(const auto& xz:points){
        std::vector<std::pair<float,std::int32_t>> heights;std::vector<float> down;
        for(std::size_t i=0;i<s.collision_triangles.size();++i){
            const auto& t=s.collision_triangles[i];float y=0;
            if(std::abs(t.normal[1])<kWalkableNormalY||!CollisionTriangleHeightAtXZ(t,xz[0],xz[1],&y))continue;
            std::int32_t owner=0;
            if(i>=c.collision_base)for(const auto& d:s.doors)if(i>=d.collision_first&&i<d.collision_first+d.collision_count){owner=d.actor_reference;break;}
            if(i>=c.collision_base&&!owner)owner=-1;
            heights.push_back({y,owner});if(t.normal[1]<0)down.push_back(y);
        }
        std::ranges::sort(heights,std::greater<>{});
        heights.erase(std::unique(heights.begin(),heights.end(),[](const auto& a,const auto& b){return std::abs(a.first-b.first)<.005F&&a.second==b.second;}),heights.end());
        std::string text;char item[96];
        for(const auto& [y,owner]:heights){
            const std::array<float,3> above{xz[0],y+.5F,xz[1]};
            const auto world=AddVector(RotateYaw(above,-c.source_yaw),c.source_origin);
            const std::array<float,3> unreal{-world[2]/kMetersPerUnrealUnit,world[0]/kMetersPerUnrealUnit,world[1]/kMetersPerUnrealUnit};
            const bool lethal=c.zones.IsLethal(unreal),pain=c.zones.PainAt(unreal).pain;
            const bool under=std::ranges::any_of(down,[&](float d){return std::abs(d-y)<.005F;});
            std::snprintf(item,sizeof(item),"%s%.2f%s%s%s",text.empty()?"":";",y,under?"v":"",lethal?"!L":pain?"!P":"",owner>0?("@"+std::to_string(owner)).c_str():owner<0?"@x":"");
            text+=item;
        }
        const auto& near=NearMountWalls(s.mount_walls,s.doors,{xz[0],heights.empty()?0:heights.front().first,xz[1]});
        unsigned mount=0;
        for(const auto& t:near)if(t.minimum[0]<=xz[0]+1&&t.maximum[0]>=xz[0]-1&&t.minimum[2]<=xz[1]+1&&t.maximum[2]>=xz[1]-1)++mount;
        HPVR_LOGI("[hpvr.bench.floors] x=%.2f z=%.2f surfaces=%s mount_walls_1m=%u",xz[0],xz[1],text.empty()?"NONE":text.c_str(),mount);
    }
}

// Bench-only `aim gnome`: the centre of the nearest Tut1Gnome a Flipendo can still stun (awake, not
// knocked back or dizzy), else the nearest one that is not stunned yet. The gnome fight (Lev3_Dungeon Counter1 -> KN2)
// cannot be aimed from a fixed script: the gnomes run to their safe spots and then at Harry.
bool QuestScene::BenchNearestGnome(const std::array<float,3>& body,std::array<float,3>* target) const{
    const auto& s=*state_;const auto& c=s.challenge;float best=std::numeric_limits<float>::infinity();int rank=2;
    for(const auto& a:s.character_draws){
        if(!a.enabled||AsciiFold(a.class_name)!="tut1.tut1gnome")continue;
        const auto motion=c.gnome_motion.find(a.actor_reference);
        const bool open=motion==c.gnome_motion.end()||gnome::Targetable(motion->second);
        const int r=open&&c.gnome_active.contains(a.actor_reference)?0:open?1:2;if(r==2)continue;
        auto centre=AddVector(a.base_origin,a.cutscene_offset);centre[1]+=gnome::kCollisionHalfHeightMeters;
        const auto d=SubtractVector(centre,body);const float distance=std::sqrt(DotVector(d,d));
        if(r<rank||(r==rank&&distance<best)){rank=r;best=distance;*target=centre;}
    }
    return rank<2;
}

// Bench-only `aim class <folded class>`: the centre of the nearest enabled actor of that class (a doxie that
// swoops at Harry cannot be aimed from a fixed script; a player looks at it). Input only: the head turns, nothing else changes.
bool QuestScene::BenchNearestClass(const std::string& folded_class,const std::array<float,3>& body,std::array<float,3>* target) const{
    const auto& s=*state_;float best=std::numeric_limits<float>::infinity();
    for(const auto& a:s.character_draws){
        if(!a.enabled||AsciiFold(a.class_name)!=folded_class)continue;
        const auto centre=AddVector(a.base_origin,a.cutscene_offset);
        const auto d=SubtractVector(centre,body);const float distance=std::sqrt(DotVector(d,d));
        if(distance<best){best=distance;*target=centre;}
    }
    return std::isfinite(best);
}

// Bench-only `walls x y z r`: every collision triangle that is NOT walkable (a wall or a steep
// face) whose bounds meet the cube of half-size r around the scene point, with its owner (mover ref, @x for
// challenge props, else world), normal and bounds. Read-only: answers "what stopped Harry here".
void QuestScene::BenchWalls(const std::array<float,3>& p,float r){
    auto& s=*state_;auto& c=s.challenge;unsigned n=0,total=0;
    for(std::size_t i=0;i<s.collision_triangles.size();++i){
        const auto& t=s.collision_triangles[i];
        if(std::abs(t.normal[1])>=kWalkableNormalY)continue;
        bool meet=true;for(unsigned k=0;k<3;++k)if(t.maximum[k]<p[k]-r||t.minimum[k]>p[k]+r){meet=false;break;}
        if(!meet)continue;++total;if(n>=60)continue;++n;
        std::int32_t owner=0;
        if(i>=c.collision_base)for(const auto& d:s.doors)if(i>=d.collision_first&&i<d.collision_first+d.collision_count){owner=d.actor_reference;break;}
        if(i>=c.collision_base&&!owner)owner=-1;
        HPVR_LOGI("[hpvr.bench.walls] tri=%zu owner=%d n=%.2f,%.2f,%.2f x=%.2f..%.2f y=%.2f..%.2f z=%.2f..%.2f",i,owner,
            t.normal[0],t.normal[1],t.normal[2],t.minimum[0],t.maximum[0],t.minimum[1],t.maximum[1],t.minimum[2],t.maximum[2]);
    }
    HPVR_LOGI("[hpvr.bench.walls] status=DONE at=%.2f,%.2f,%.2f r=%.2f listed=%u total=%u",p[0],p[1],p[2],r,n,total);
}
