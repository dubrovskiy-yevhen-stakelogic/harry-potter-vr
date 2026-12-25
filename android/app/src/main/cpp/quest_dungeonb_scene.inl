// Scene adapter for hpvr::quest::dungeonb (Lev3_DungeonB, and
// any map with a Hub3.BloodyBaron). Include inside quest_scene.cpp's
// anonymous namespace after its helpers (RotateYaw, ActorLocalPosition,
// AsciiFold, CharacterDraw). Like the other .inl files it has no #include of its own:
// quest_scene.cpp includes "hpvr/quest_dungeonb.h" at file scope, so dungeonb:: names resolve to
// the real hpvr::quest::dungeonb and not to an anonymous-namespace copy. Pure helpers only: no
// audio, renderer, graph or save access, so the host test compiles it as-is.

// Scene metres (OpenXR axes relative to PlayerStart) <-> Unreal units, the
// frame the director runs in.
struct DungeonBFrame {
    hpvr_hp1_player_start_report start{};
    float yaw = 0;
    [[nodiscard]] dungeonb::Vec3 ToUnreal(const std::array<float, 3>& scene) const {
        const auto package = RotateYaw(scene, -yaw);
        const std::array<float, 3> absolute{package[0] + start.position_m[0], package[1] + start.position_m[1],
                                            package[2] + start.position_m[2]};
        return {-absolute[2] / kMetersPerUnrealUnit, absolute[0] / kMetersPerUnrealUnit, absolute[1] / kMetersPerUnrealUnit};
    }
    [[nodiscard]] std::array<float, 3> ToScene(const dungeonb::Vec3& unreal) const {
        return RotateYaw({unreal[1] * kMetersPerUnrealUnit - start.position_m[0],
                          unreal[2] * kMetersPerUnrealUnit - start.position_m[1],
                          -unreal[0] * kMetersPerUnrealUnit - start.position_m[2]}, yaw);
    }
    // Unreal yaw units -> CharacterDraw yaw, as base_yaw.
    [[nodiscard]] float DrawYaw(float yaw_units) const { return authored_pose::MeshYaw(yaw, yaw_units); }
    // A horizontal Unreal direction -> scene direction (no translation).
    [[nodiscard]] std::array<float, 3> DirectionToScene(const dungeonb::Vec3& unreal) const {
        return RotateYaw({unreal[1], unreal[2], -unreal[0]}, yaw);
    }
};

// Harry for the director: body centre in scene metres, the ZoneInfo actor
// he stands in (0 = none) and whether a cutscene holds him.
inline dungeonb::HarryState MakeDungeonBHarry(const DungeonBFrame& frame, const std::array<float, 3>& body_centre,
                                              std::int32_t zone_actor, bool cutscene, bool alive) {
    dungeonb::HarryState harry;
    harry.location = frame.ToUnreal(body_centre);
    harry.zone = zone_actor;
    harry.in_cutscene = cutscene;
    harry.alive = alive;
    return harry;
}

// Baron poses -> their skeletal draws (skbloodybaronMesh). Positions become
// cutscene_offset deltas from the authored origin, like the grounds patrol.
inline std::size_t ApplyBaronPoses(const DungeonBFrame& frame, const std::vector<dungeonb::BaronPose>& poses,
                                   std::vector<CharacterDraw>& draws) {
    std::size_t applied = 0;
    for (const auto& pose : poses) {
        for (auto& draw : draws) {
            if (draw.actor_reference != pose.reference) continue;
            const auto scene = frame.ToScene(pose.location);
            draw.cutscene_offset = {scene[0] - draw.base_origin[0], scene[1] - draw.base_origin[1], scene[2] - draw.base_origin[2]};
            draw.desired_yaw = frame.DrawYaw(pose.yaw_units);
            draw.enabled = pose.visible;
            draw.collision_disabled = true;  // the Baron never blocks Harry (bBlockPlayers=False)
            const auto clip = AsciiFold(pose.clip);
            if (draw.clips.contains(clip) && draw.active_clip != clip) {
                draw.active_clip = clip;
                draw.animation_time = 0;
            }
            draw.animation_loop = pose.loop;
            ++applied;
            break;
        }
    }
    return applied;
}

// Length of the owned Reaction2Harry clip, for Director::SetStunSeconds.
inline float BaronStunSeconds(const std::vector<CharacterDraw>& draws) {
    for (const auto& draw : draws) {
        if (AsciiFold(draw.class_name) != "hub3.bloodybaron") continue;
        if (const auto found = draw.clips.find("reaction2harry"); found != draw.clips.end() && found->second.duration > 0)
            return found->second.duration;
    }
    return dungeonb::kDefaultStunSeconds;
}

// Director requests in scene terms. Graph-facing requests (Touch/Signal) go
// through dungeonb::ApplyGraphRequests before this.
struct DungeonBActions {
    float damage = 0;                       // retail raw damage (nGhostDamage); dungeonb::ApplyRetailDamage scales it
    std::array<float, 3> push{};            // comfort push-back, scene metres
    bool pit_death = false;                 // BeginChallengeDeath("PIT")
    int house_points = 0;                   // dungeonb::ApplySignedHousePoints
    unsigned flashes = 0;                   // view-flash triggers
    std::vector<std::int32_t> hide, close_movers, untrigger_lights;
};
// The Director owns the Touch/UnTouch edges of Baron class-proximity
// triggers (it emits touch_triggers and UnTriggers on leave). The generic
// class-proximity loop in quest_challenge_runtime.inl must skip these zones
// while the Director is loaded, or every Baron entry touches the trigger
// twice. `proximity_class` is the folded ClassProximityType leaf.
[[nodiscard]] inline bool DungeonBOwnsProximityClass(const std::string& proximity_class) {
    return proximity_class == "bloodybaron";
}

// Director one-shots the scene plays. On a map with gargoyles AdvanceLumosScene already plays
// gargoyle_eyes_growl once per reveal; the Director's copy would double it.
[[nodiscard]] inline bool DungeonBPlaysSound(std::string_view asset, bool lumos_active) {
    return !(lumos_active && AsciiFold(asset) == AsciiFold(dungeonb::kGrowlSound));
}

inline constexpr float kBaronPushMeters = .6F;
inline DungeonBActions TranslateDungeonBRequests(const DungeonBFrame& frame, const dungeonb::DirectorRequests& requests) {
    DungeonBActions actions;
    actions.damage = requests.damage;
    if (requests.damage > 0) {
        const auto direction = frame.DirectionToScene(requests.push_direction);
        actions.push = {direction[0] * kBaronPushMeters, 0, direction[2] * kBaronPushMeters};
    }
    actions.pit_death = requests.pit_death;
    actions.house_points = requests.house_points;
    actions.flashes = requests.flashes;
    actions.hide = requests.hide_actors;
    actions.close_movers = requests.close_movers;
    actions.untrigger_lights = requests.untrigger_lights;
    return actions;
}

// Engine.Trigger.UnTouch -> TriggerLight.UnTrigger on the drawn light. The
// Touch half reaches world_fx through the graph's actor_trigger effect; the
// UnTouch half only exists in the Director, so the scene forwards it here or
// a TriggerControl torch the Baron blew out would stay dark. Returns the
// number of world_fx lights found.
inline unsigned UnTriggerDungeonBLights(world_fx::World& fx, const std::vector<std::int32_t>& references) {
    unsigned found = 0;
    for (const auto reference : references)
        if (const auto light = fx.light_by_reference.find(reference); light != fx.light_by_reference.end() &&
            light->second < fx.lights.size()) {
            trigger_light::UnTrigger(fx.lights[light->second]);
            ++found;
        }
    return found;
}
