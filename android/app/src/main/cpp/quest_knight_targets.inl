// Spell targets that take the hit with no effect.
//
// Retail HProps.Knight class defaults: eVulnerableToSpell=13 (SPELL_Flipendo), bProjTarget=True,
// bBlockActors=True. HPBase target.setTarget stops TraceActors on the first bProjTarget/bBlockActors
// actor and LockOn()s it when bProjTarget is set; when the trace finds nothing, baseHarry.ExtendTarget
// locks a visible bProjTarget actor within +-4000 rotation units of the aim (512 uu). LockOn calls
// baseWand.ChooseSpell(victim.eVulnerableToSpell) = spellFlip, so the reticle locks on a suit of armour
// and the cast is a Flipendo bolt that flies to it.
// Knight.idle.TakeSpellEffect logs and returns super.TakeSpellEffect(spell) before the commented-out
// wobble / firecracker code; baseProps.TakeSpellEffect has no Flipendo branch, so it returns false and
// baseSpell.ProcessTouch spawns no hit effects (no spell_hit sound, no react particles) and destroys the bolt.
// The port drew knights as plain solid props: no lock, a Classic trigger press gave spell_dud, a gesture
// cast flew past. Here such a knight is a Flipendo target that absorbs the bolt.
//
// Only placed knights whose own properties keep the lock. Lev_Tut1 (6), Lev_Tut3 (4), Lev_Tut3b (6) and
// Lev3_Intro (7) serialize bProjTarget=False on every knight, so retail never locks those and neither does
// the port (maps 0, 3, 4 and 14 have no absorbers). Resolved from the census after the prepared cache, so
// the cooked prop schema is unchanged.
//
// Body: the trace meets the knight's collision cylinder (the instance's CollisionRadius / CollisionHeight,
// else the class chain: baseProps 30 / 30; DrawScale does not scale collision in UE1), so that cylinder is
// the first-hit target. The drawn box (Lev3_Troll's DrawScale-3 knights are 5.8 m tall on a 1.2 m cylinder)
// only stands in for ExtendTarget: it locks the knight when the aim ray found no other target.
//
// Reward knights carry a spellTrigger inside (Lev3_PreDungeon Knight2 / Knight5 with spellTrigger23 / 24,
// map 16): while that trigger is live and the aim ray reaches it, the trigger owns the shot; a ray that
// meets only the knight is absorbed.
inline constexpr unsigned kKnightVulnerability=13;  // ESpellType SPELL_Flipendo, Knight class default
inline constexpr float kKnightClassCollisionUnits=30;  // baseProps CollisionRadius = CollisionHeight = 30 (fallback)
inline bool IsSpellAbsorbingPropClass(std::string_view cls){return cls=="hprops.knight";}

// SpellAbsorber (the record) is declared in quest_challenge_scene.inl, before ChallengeRuntime.

// Placed knights with effective bProjTarget True and eVulnerableToSpell Flipendo, sorted by reference.
// class_default(property,fallback) reads HProps.Knight's class chain; it runs only for a knight that does
// not serialize its own CollisionRadius / CollisionHeight.
template<class ClassDefault>
std::vector<SpellAbsorber> SpellAbsorberActors(const wand::Hp1ActorVisualCensus& census,
    const hpvr_hp1_player_start_report& start,float yaw,ClassDefault&& class_default){
    std::vector<SpellAbsorber> out;
    std::optional<float> class_radius,class_height;
    for(const auto& actor:census.actors){
        if(!IsSpellAbsorbingPropClass(AsciiFold(actor.qualified_class_name)))continue;
        bool proj_target=true;
        for(const auto& p:actor.serialized_properties)
            if(p.boolean_value_serialized&&AsciiFold(p.name)=="bprojtarget")proj_target=p.boolean_value;
        if(!proj_target||SerializedByte(actor,"evulnerabletospell").value_or(kKnightVulnerability)!=kKnightVulnerability)continue;
        float radius=0,height=0;
        if(actor.collision_radius_serialized)radius=actor.collision_radius;
        else{if(!class_radius)class_radius=class_default("collisionradius",kKnightClassCollisionUnits);radius=*class_radius;}
        if(actor.collision_height_serialized)height=actor.collision_height;
        else{if(!class_height)class_height=class_default("collisionheight",kKnightClassCollisionUnits);height=*class_height;}
        if(!std::isfinite(radius)||!std::isfinite(height)||radius<=0||height<=0||radius>1000||height>1000)continue;
        const auto center=ActorLocalPosition(actor,start,yaw);
        const float r=radius*kMetersPerUnrealUnit,h=height*kMetersPerUnrealUnit;
        out.push_back({actor.actor_reference,{center[0]-r,center[1]-h,center[2]-r},{center[0]+r,center[1]+h,center[2]+r},{},{}});
    }
    std::ranges::sort(out,{},&SpellAbsorber::reference);
    return out;
}

// Keeps the absorbers that are drawn as challenge props (a knight the port does not draw cannot be aimed
// at) and copies their drawn boxes.
inline void AttachSpellAbsorberDraws(std::vector<SpellAbsorber>& absorbers,const std::vector<ChallengeProp>& props){
    std::erase_if(absorbers,[&](SpellAbsorber& k){
        const auto prop=std::ranges::find_if(props,[&](const auto& p){return p.reference==k.reference&&IsSpellAbsorbingPropClass(p.name);});
        if(prop==props.end())return true;
        k.draw_minimum=prop->minimum;k.draw_maximum=prop->maximum;return false;
    });
}

inline const SpellAbsorber* FindSpellAbsorber(const std::vector<SpellAbsorber>& absorbers,std::int32_t reference){
    const auto it=std::ranges::lower_bound(absorbers,reference,{},&SpellAbsorber::reference);
    return it!=absorbers.end()&&it->reference==reference?&*it:nullptr;
}

// True when spell zone `zone` stands in the knight's collision box grown by `margin` metres.
inline bool SpellZoneInsideAbsorber(const SpellAbsorber& knight,const ChallengeSpatial& zone,float margin=1.0F){
    if(!zone.spell)return false;
    for(unsigned axis=0;axis<3;++axis)
        if(zone.position[axis]<knight.minimum[axis]-margin||zone.position[axis]>knight.maximum[axis]+margin)return false;
    return true;
}

// True when a live spell trigger (live(reference): active and not consumed) stands inside the knight.
template<class Live>
bool SpellAbsorberYieldsToTrigger(const SpellAbsorber& knight,const std::vector<ChallengeSpatial>& zones,Live&& live,float margin=1.0F){
    for(const auto& zone:zones)if(SpellZoneInsideAbsorber(knight,zone,margin)&&live(zone.reference))return true;
    return false;
}

// True when `target` is a spell trigger inside the knight (the aim ray already reached the reward trigger).
inline bool SpellAbsorberOwnsTarget(const SpellAbsorber& knight,const std::vector<ChallengeSpatial>& zones,std::int32_t target,float margin=1.0F){
    if(target==0)return false;
    for(const auto& zone:zones)if(zone.reference==target&&SpellZoneInsideAbsorber(knight,zone,margin))return true;
    return false;
}

// The reference of the absorbing knight the bolt touched, or 0.
inline std::int32_t SpellAbsorbedBy(const std::vector<SpellAbsorber>& absorbers,std::int32_t reference){
    return reference!=0&&FindSpellAbsorber(absorbers,reference)?reference:0;
}
