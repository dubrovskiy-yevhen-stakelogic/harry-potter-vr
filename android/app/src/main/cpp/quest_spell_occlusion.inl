// Knight lock respects world occlusion.
//
// Retail HPBase target.setTarget locks a knight in two ways:
//  1. TraceActors from Harry's Location along the aim (512 uu): the first bProjTarget/bBlockActors actor.
//     UE1 MultiLineCheck stops at the first world hit, so a wall in front of the knight wins. The port's
//     first-hit test already clips every target at the world ray (`nearest` in FindChallengeSpellTarget).
//  2. When that trace found nothing: baseHarry.ExtendTarget, `foreach VisibleActors(class'Actor', HitActor)`
//     with HitActor.bProjTarget, inside +-4000 yaw/pitch units of the aim and within 512 uu.
//     VisibleActors only returns actors whose Location the level BSP does not hide from Harry's Location
//     (FastLineCheck against the level Model; movers, props and BlockAll actors do not hide anything).
// The port stands in for (1) with the knight's collision cylinder and for (2) with its drawn box
// (quest_knight_targets.inl). Lev4_Sneak Knight0 (map 22) locked through its niche wall from behind through the CYLINDER
// test: the cylinder (CollisionRadius 16 uu) touches the wall, so the aim ray met the wall face and the cylinder's
// back face at practically the same distance (z -69.20 / -69.19) and the tie went to the knight. (The drawn box
// ends 0.21 m in front of that wall, so it never reached through; its VisibleActors line is added because retail
// ExtendTarget has it.) So a cylinder hit within 5 cm of the world hit, and every drawn-box lock, need the retail
// VisibleActors line: Harry's capsule centre (the aim origin until the capsule is live) to the knight's Location
// (the collision cylinder centre) must not meet level geometry, i.e. the static collision before
// challenge.collision_base (movers and props come after it). Known gap: BlockAll fences appended before
// collision_base (map 16 HF2 fences, Lev3_DungeonB aisle walls) count as level geometry here; retail ignores them.
// Cost: only for a knight whose box the aim ray enters (cylinder: only the tie case), one pass over the static
// triangles with a bounding-box reject before the Moller-Trumbore test (maps 16, 19, 20, 22: 1-6 knights).

// Static level collision: triangles before `collision_base` (all of them when the base is not set).
inline std::span<const CollisionTriangle> SpellLevelTriangles(const std::vector<CollisionTriangle>& triangles,std::size_t collision_base){
    const std::span<const CollisionTriangle> all(triangles);
    return collision_base>0&&collision_base<=all.size()?all.first(collision_base):all;
}

// Entry distance of the ray into the box when it enters before `limit`, else nullopt (slab test as in
// FindChallengeSpellTarget's `test`).
inline std::optional<float> SpellRayBoxEntry(const std::array<float,3>& origin,const std::array<float,3>& direction,
    const std::array<float,3>& low,const std::array<float,3>& high,float limit){
    float a=0,b=limit;
    for(unsigned axis=0;axis<3;++axis){
        if(std::abs(direction[axis])<1e-6F){if(origin[axis]<low[axis]||origin[axis]>high[axis])return std::nullopt;continue;}
        float l=(low[axis]-origin[axis])/direction[axis],h=(high[axis]-origin[axis])/direction[axis];
        if(l>h)std::swap(l,h);a=std::max(a,l);b=std::min(b,h);
    }
    if(b<a||b<=0||a>limit)return std::nullopt;
    return a;
}

// Retail VisibleActors for an absorbing knight: true when the line from Harry's Location (`from`) to the knight's
// Location (its collision cylinder centre) meets none of `triangles` (pass the level geometry: SpellLevelTriangles). The knight's own triangles (any triangle lying
// inside the knight's drawn box or cylinder, grown by 5 cm) are not level geometry and are skipped, so a niche wall
// that touches the knight's cylinder still hides it from behind (Lev4_Sneak Knight0: CollisionRadius 16 uu, its back
// against the wall), while the wall behind it never hides it from the front (the line ends at the centre).
template<class Triangles>
bool SpellAbsorberVisible(const SpellAbsorber& knight,const std::array<float,3>& from,const Triangles& triangles){
    const std::array<float,3> center{(knight.minimum[0]+knight.maximum[0])*.5F,(knight.minimum[1]+knight.maximum[1])*.5F,
        (knight.minimum[2]+knight.maximum[2])*.5F};
    const std::array<float,3> delta{center[0]-from[0],center[1]-from[1],center[2]-from[2]};
    const float length=std::sqrt(delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2]);
    if(!std::isfinite(length))return false;
    if(length<.05F)return true;
    const std::array<float,3> d{delta[0]/length,delta[1]/length,delta[2]/length};
    std::array<float,3> low=knight.draw_minimum,high=knight.draw_maximum;
    for(unsigned axis=0;axis<3;++axis){
        low[axis]=std::min(low[axis],knight.minimum[axis])-.05F;high[axis]=std::max(high[axis],knight.maximum[axis])+.05F;}
    const auto cross=[](const std::array<float,3>& a,const std::array<float,3>& b)->std::array<float,3>{
        return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};};
    const auto dot=[](const std::array<float,3>& a,const std::array<float,3>& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    const auto sub=[](const std::array<float,3>& a,const std::array<float,3>& b)->std::array<float,3>{return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};};
    std::array<float,3> seg_low{},seg_high{};
    for(unsigned axis=0;axis<3;++axis){seg_low[axis]=std::min(from[axis],center[axis]);seg_high[axis]=std::max(from[axis],center[axis]);}
    for(const auto& t:triangles){
        bool apart=false;  // the triangle's bounds miss the segment's bounds: no hit possible
        for(unsigned axis=0;axis<3&&!apart;++axis)
            apart=std::max({t.vertices[0][axis],t.vertices[1][axis],t.vertices[2][axis]})<seg_low[axis]||
                  std::min({t.vertices[0][axis],t.vertices[1][axis],t.vertices[2][axis]})>seg_high[axis];
        if(apart)continue;
        bool own=true;
        for(const auto& v:t.vertices)for(unsigned axis=0;axis<3;++axis)if(v[axis]<low[axis]||v[axis]>high[axis])own=false;
        if(own)continue;
        const auto e1=sub(t.vertices[1],t.vertices[0]),e2=sub(t.vertices[2],t.vertices[0]);
        const auto p=cross(d,e2);const float det=dot(e1,p);
        if(std::abs(det)<1e-7F)continue;
        const auto s=sub(from,t.vertices[0]);
        const float u=dot(s,p)/det;if(u<0||u>1)continue;
        const auto q=cross(s,e1);const float v=dot(d,q)/det;if(v<0||u+v>1)continue;
        const float hit=dot(e2,q)/det;
        if(hit>=.01F&&hit<length-.02F)return false;
    }
    return true;
}

// ---- Retail TraceActors cylinders for Venomous Tentacula heads ----
// Retail HPBase target.setTarget runs `foreach TraceActors` from Harry's Location and stops at the first actor with
// bProjTarget || bBlockActors, at that actor's collision cylinder (CollisionRadius / CollisionHeight). It calls
// ExtendTarget only when that trace found nothing. The port's aim (QuestScene::UpdateBasicCast) stops at the
// mesh-derived box of every drawn character instead. A Hog2.VenomousTent2 head hangs in front of its root
// (Hog2.VenomousTent1, the Incendio target): its drawn box (about 0.42 m half width, the stalk's height) hid the root
// from the whole head side on Lev2_Fire2 (map 11), where retail's head is a disc of CollisionRadius 16 uu and
// CollisionHeight 5 uu (instance R 16 + bBlockActors True; class defaults R 5, H 5, bBlockActors False, bProjTarget
// False through baseChar). For these classes the aim blocker is the retail cylinder at the retail Location, and an
// instance that is neither bBlockActors nor bProjTarget does not stop the aim at all.
struct RetailAimCylinder{std::int32_t reference{};bool blocks{};std::array<float,3> minimum{},maximum{};};
inline bool UsesRetailAimCylinder(std::string_view folded_class){return folded_class=="hog2.venomoustent2";}

// One class-default value through the super chain (as ClassDefaultFloat: owned System packages, UE1 merge order).
struct RetailClassValue{std::optional<bool> boolean;std::optional<float> number;};
inline RetailClassValue RetailClassDefault(const std::filesystem::path& data_root,std::string qualified,std::string_view property){
    const auto wanted=AsciiFold(property);
    for(unsigned depth=0;depth<8&&!qualified.empty();++depth){
        const auto dot=qualified.find('.');if(dot==std::string::npos)return {};
        const auto package=data_root/"system"/(qualified.substr(0,dot)+".u");
        const auto name=AsciiFold(qualified.substr(dot+1));
        const auto table=wand::inspect_hp1_package_link_table(package);
        if(table.status!=wand::Hp1ProfileStatus::ok)return {};
        const auto def=std::ranges::find_if(table.exports,[&](const auto& e){
            return e.qualified_class_name=="Core.Class"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==name;});
        if(def==table.exports.end())return {};
        const auto defaults=wand::inspect_hp1_class_visual_defaults(package,def->reference);
        if(defaults.status!=wand::Hp1ProfileStatus::ok)return {};
        if(wanted=="collisionheight"&&defaults.collision_height_serialized)return {std::nullopt,defaults.collision_height};
        for(const auto& p:defaults.serialized_properties)if(AsciiFold(p.name)==wanted){
            if(p.boolean_value_serialized)return {p.boolean_value,std::nullopt};
            if(p.value.size()==4){float v=0;std::memcpy(&v,p.value.data(),4);if(std::isfinite(v))return {std::nullopt,v};}
        }
        const auto& super=defaults.super_object_path;if(super.empty())return {};
        qualified=(super.size()>=2?super[super.size()-2]:qualified.substr(0,dot))+"."+super.back();
    }
    return {};
}

// Retail aim cylinders of the placed actors whose class uses one, sorted by reference. class_default(qualified class,
// property) gives the class chain's value; it is asked only for what an instance does not serialize.
template<class ClassDefault>
std::vector<RetailAimCylinder> RetailAimCylinders(const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,ClassDefault&& class_default){
    std::vector<RetailAimCylinder> out;
    for(const auto& actor:census.actors){
        if(!UsesRetailAimCylinder(AsciiFold(actor.qualified_class_name)))continue;
        const auto flag=[&](std::string_view name){
            for(const auto& p:actor.serialized_properties)if(p.boolean_value_serialized&&AsciiFold(p.name)==name)return p.boolean_value;
            return class_default(actor.qualified_class_name,name).boolean.value_or(false);};
        const float radius=actor.collision_radius_serialized?actor.collision_radius:
            class_default(actor.qualified_class_name,"collisionradius").number.value_or(0.0F);
        const float height=actor.collision_height_serialized?actor.collision_height:
            class_default(actor.qualified_class_name,"collisionheight").number.value_or(0.0F);
        RetailAimCylinder c;c.reference=actor.actor_reference;
        c.blocks=(flag("bblockactors")||flag("bprojtarget"))&&std::isfinite(radius)&&std::isfinite(height)&&
            radius>0&&height>0&&radius<1000&&height<1000;
        if(c.blocks){
            const auto center=ActorLocalPosition(actor,start,yaw);
            const float r=radius*kMetersPerUnrealUnit,h=height*kMetersPerUnrealUnit;
            c.minimum={center[0]-r,center[1]-h,center[2]-r};c.maximum={center[0]+r,center[1]+h,center[2]+r};
        }
        out.push_back(c);
    }
    std::ranges::sort(out,{},&RetailAimCylinder::reference);
    return out;
}
inline const RetailAimCylinder* FindRetailAimCylinder(const std::vector<RetailAimCylinder>& cylinders,std::int32_t reference){
    const auto it=std::ranges::lower_bound(cylinders,reference,{},&RetailAimCylinder::reference);
    return it!=cylinders.end()&&it->reference==reference?&*it:nullptr;
}
