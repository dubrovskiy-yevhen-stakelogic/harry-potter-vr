// Quidditch VR head clearance from the hedge cards. Lev2_Quid1 / Lev3_Quid2 ring the pitch with large crossed NotSolid
// cards (QuidTrees1, Treetops). Retail flies Harry through them freely and frames him from the LockAroundHarry camera 200
// uu behind, so its view never sits in a card; with no steering BroomHarry stops at BlockAll3 with the first-person eye
// 1.3 m from one (the view is magnified leaves). The VR eye is the camera: in free flight it keeps the retail camera
// distance from those cards. The step slides along a card; a step that would come closer is cut. It is a VR comfort
// clamp, not a wall: no bump, sound or damage (retail has none there). Included in quest_scene.cpp after
// quest_quidditch_scene.inl. Cost: one point-triangle test per card triangle (map 13: 36 cards, map 21: 18) per
// free-flight frame.
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
inline constexpr float kQuidditchHeadCardClearanceMeters = 200.0F * kMetersPerUnrealUnit;

// The map's NotSolid BSP triangles (the cards); the collision mesh leaves them out.
inline std::vector<CollisionTriangle> QuidditchFoliageCards(const std::vector<GpuVertex>& vertices,std::size_t map_vertices){
    std::vector<CollisionTriangle> out;
    for(std::size_t i=0;i+2<std::min(map_vertices,vertices.size());i+=3){
        if(!(vertices[i].polygon_flags&kPolyNotSolid)||!(vertices[i+1].polygon_flags&kPolyNotSolid)||!(vertices[i+2].polygon_flags&kPolyNotSolid))continue;
        CollisionTriangle t;
        for(unsigned k=0;k<3;++k)t.vertices[k]={vertices[i+k].position[0],vertices[i+k].position[1],vertices[i+k].position[2]};
        if(!NormalizeVector(CrossVector(SubtractVector(t.vertices[1],t.vertices[0]),SubtractVector(t.vertices[2],t.vertices[0])),&t.normal))continue;
        t.minimum=t.maximum=t.vertices[0];
        for(unsigned k=1;k<3;++k)for(unsigned a=0;a<3;++a){t.minimum[a]=std::min(t.minimum[a],t.vertices[k][a]);t.maximum[a]=std::max(t.maximum[a],t.vertices[k][a]);}
        out.push_back(t);
    }
    return out;
}

// Distance from `p` to the nearest card within `reach` (infinity if none); `away` = unit way from it to `p`.
inline float NearestFoliageCard(const std::vector<CollisionTriangle>& cards,const std::array<float,3>& p,float reach,std::array<float,3>* away=nullptr){
    float best=std::numeric_limits<float>::infinity();
    for(const auto& t:cards){
        if(p[0]<t.minimum[0]-reach||p[0]>t.maximum[0]+reach||p[1]<t.minimum[1]-reach||p[1]>t.maximum[1]+reach||
           p[2]<t.minimum[2]-reach||p[2]>t.maximum[2]+reach)continue;
        const auto d=SubtractVector(p,ClosestPointOnTriangle(p,t));const float l=std::sqrt(DotVector(d,d));
        if(l<best){best=l;if(away&&!NormalizeVector(d,away))*away=t.normal;}
    }
    return best;
}

// The free-flight step from `from` to `to`, kept `clearance` from the cards. Returns the allowed eye position;
// `held` tells the step was cut (a wall contact with `normal`).
inline std::array<float,3> KeepHeadClearOfCards(const std::vector<CollisionTriangle>& cards,const std::array<float,3>& from,
    const std::array<float,3>& to,float clearance,bool* held,std::array<float,3>* normal){
    *held=false;
    std::array<float,3> away{};
    const float now=NearestFoliageCard(cards,to,clearance,&away);
    if(!(now<clearance))return to;
    const float was=NearestFoliageCard(cards,from,clearance+1.0F);
    if(now>=std::min(was,clearance)-.0005F)return to;  // leaving the band, or not closer
    auto step=SubtractVector(to,from);
    if(const float into=DotVector(step,away);into<0)step=AddVector(step,ScaleVector(away,-into));
    auto next=AddVector(from,step);
    if(NearestFoliageCard(cards,next,clearance)<std::min(was,clearance)-.0005F)next=from;
    *held=true;*normal=away;
    return next;
}
#endif
