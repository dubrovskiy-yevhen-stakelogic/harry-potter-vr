// Pickup touch rules. Included at the top of quest_challenge_runtime.inl (after the troll
// runtime).

// HProps.Jellybean auto state beano, Tick: `if(vsize(Location-PlayerHarry.Location)<60) GotoState('killbean')`.
// A bean flies to Harry from 60 uu (1.2 m) round his centre in every direction; the port's touch
// cylinder (.85 m across, .9 m up, with a line-of-sight trace) missed beans a retail Harry takes.
inline constexpr float kJellybeanAttractMeters=60.0F*kMetersPerUnrealUnit;

// The troll chase auto-vault (VR deviation) lifts Harry 84 uu over the take-off lip that a retail Harry
// runs across on foot; the ground line of the vault takes the lip beans as his feet would.
template<class SceneState>
std::optional<std::array<float,3>> PickupVaultBody(const SceneState& s){
    if(!HasTrollChase(s.map_id)||!s.troll.chase||!s.troll.vault.active)return std::nullopt;
    return TrollToLocal(s.troll,troll::VaultGroundPoint(s.troll.vault));
}

inline bool CanTouchPickup(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& body,
                           const std::optional<std::array<float,3>>& vault_body,const BeanDraw& pickup){
    const auto at=BeanWorldPosition(pickup);
    const auto touches=[&](const std::array<float,3>& centre){
        if(CanCollectBean(triangles,centre,at,pickup.reach,pickup.reach_height))return true;
        if(pickup.kind!=0)return false;  // frogs, cards and stars keep their own touch
        // Retail tests the distance alone (no trace), so a bean in a slot beside a pedestal is taken from
        // the floor next to it, as it is in retail.
        const auto d=SubtractVector(at,centre);
        return DotVector(d,d)<kJellybeanAttractMeters*kJellybeanAttractMeters;
    };
    return touches(body)||(vault_body&&touches(*vault_body));
}
