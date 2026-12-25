// Lev5_Snare (campaign row 25) scene state, CPU-shared: the
// scene loader and the prepare read-back build the same runtime from the owned
// census and HPModels.u. Included by quest_scene.cpp after
// quest_creatures_runtime.inl and quest_snare_room_runtime.inl, inside the
// scene's anonymous namespace. QuestScene hooks are in quest_snare_runtime.inl.
#pragma once

struct SnareSceneRuntime {
    snare::SnareRoom room;
    CreatureFrame frame;
    creature_sys::Context context;   // last tick's Harry, reused by event and spell hooks
    snare::OwnedSnareRoomReport report;
    bool active = false;
    float pen_fade = 0;              // head-outside-pen comfort fade, 0..1
};

// Owned census + rig + kid heads + clips. Seed 25 keeps the host playthrough
// and the device on the same GrowFast / sound draw order.
inline bool LoadSnareScene(const std::filesystem::path& data_root, const wand::Hp1ActorVisualCensus& census,
                           const hpvr_hp1_player_start_report& start, float yaw, SnareSceneRuntime& out,
                           std::string* error = nullptr) {
    out = SnareSceneRuntime{};
    out.frame.start = start;
    out.frame.yaw = yaw;
    for (const auto& a : census.actors)
        if (const auto cls = AsciiFold(a.qualified_class_name); cls.starts_with("hog2."))out.frame.placed_z.emplace(a.actor_reference, a.location_unreal.z);
    if (!snare::LoadOwnedSnareRoom(data_root, census, out.room, snare::kSnareMapId, &out.report, error)) return false;
    out.active = true;
    return true;
}

// Cooked clip durations win over the package ones when the draws carry them
// (they are the same owned track_time; the cook may have dropped a clip).
inline void BindSnareSceneClips(SnareSceneRuntime& runtime, const std::vector<CharacterDraw>& draws) {
    LoadSnareRoomClips(runtime.room, draws);
}

// Pen walls against Harry's body (scene metres). Returns the horizontal push
// that keeps him inside, or zero.
inline std::array<float, 3> SnarePenPush(const SnareSceneRuntime& runtime, const std::array<float, 3>& body) {
    auto resolved = body;
    if (!runtime.active || !ResolveSnarePen(runtime.frame, runtime.room, resolved)) return {};
    return {resolved[0] - body[0], 0.0F, resolved[2] - body[2]};
}

// Cutscene doubles move the way retail baseChar does (HPBase.u
// CutMoveTo -> SetupMoveTo -> state CutMovingTo; Tut1.CutHarry, Ron and
// Hermione inherit it): SetPhysics(PHYS_Walking), loopAnim(CutWalkAnim), the
// destination is flattened to the current z, the actor moves horizontally at
// GroundSpeed and cues on arrival from a Sleep(0.1) poll; gravity owns z. The
// placed Physics and AirSpeed are never read (the only bCutFlying/PHYS_FLYING
// branch is the dead xxxCutMovingTo state). So CutHarry1's FallingHarryDest0 ->
// Dest1 Moveto is ~29 uu horizontal at its placed GroundSpeed 20 and cues
// HarryDown at the 1.5 s poll; the 846 uu drop is the fall under zone gravity
// (about 1.33 s, so Harry lands just before the cue). Walkers (CutHarry0, RON0,
// HERMIONE0) run at their placed GroundSpeed 200. GroundSpeed absent on the
// actor falls back to the baseChar class default (50 uu/s). Harry (the player)
// and camera tracks keep the interpreter's behaviour.
inline constexpr float kSnareBaseCharGroundSpeed = 50.0F;                     // baseChar default GroundSpeed (uu/s)
inline constexpr float kSnareZoneGravityMps2 = 950.0F * kMetersPerUnrealUnit;  // ZoneInfo default ZoneGravity
inline constexpr float kSnareTerminalMps = 2500.0F * kMetersPerUnrealUnit;     // ZoneInfo default ZoneTerminalVelocity
struct SnareCastBinding { unsigned tracks = 0, class_speed = 0; };
inline SnareCastBinding BindSnareCutsceneCast(ChallengeRuntime& challenge, const wand::Hp1ActorVisualCensus& census,
                                              const std::vector<CharacterDraw>& draws, std::int32_t harry) {
    SnareCastBinding result;
    for (auto& [ref, scene] : challenge.scenes) for (auto& track : scene.tracks) {
        if (track.camera || track.actor_reference == harry) continue;
        const auto actor = std::ranges::find(census.actors, track.actor_reference, &wand::Hp1ActorVisual::actor_reference);
        const auto draw = std::ranges::find(draws, track.actor_reference, &CharacterDraw::actor_reference);
        if (actor == census.actors.end() || draw == draws.end()) continue;
        const auto clip = [&](std::string_view key) { auto c = SerializedName(*actor, key); return c == "breath" ? std::string("breathe") : c; };
        if (const auto walk = clip("cutwalkanim"); !walk.empty() && draw->clips.contains(walk)) track.walk_clip = walk;
        if (const auto idle = clip("cutidleanim"); !idle.empty() && draw->clips.contains(idle)) track.idle_clip = idle;
        const float placed = SerializedFloat(*actor, "groundspeed", 0, 0.0F);
        track.move_speed_mps = (placed > 0 ? placed : kSnareBaseCharGroundSpeed) * kMetersPerUnrealUnit;
        track.retail_moveto = true;
        result.class_speed += placed > 0 ? 0U : 1U;
        ++result.tracks;
    }
    return result;
}
// Retail Moveto duration: horizontal distance / GroundSpeed, cued from the
// state's Sleep(0.1) poll (the next 0.1 s boundary after arrival).
inline float SnareMovetoSeconds(const CutsceneTrack& track, const std::array<float, 3>& delta) {
    const float moving = std::hypot(delta[0], delta[2]) / std::max(track.move_speed_mps, 1e-3F);
    return std::max(.1F, std::ceil(moving / .1F - 1e-4F) * .1F);
}
// One frame of retail baseChar z for a bound double: within a MoveSmooth stair
// step (15 uu) of the floor it stands on it; above that it falls under zone
// gravity until it lands. Returns the new feet height (scene y, metres).
inline float SnareCastFall(CutsceneTrack& track, float feet, float floor, float step) {
    if (feet <= floor + 15.0F * kMetersPerUnrealUnit) { track.fall_mps = 0; return floor; }
    track.fall_mps = std::min(track.fall_mps + kSnareZoneGravityMps2 * step, kSnareTerminalMps);
    return std::max(floor, feet - track.fall_mps * step);
}
// The floor under a bound double: FindPropGroundBelow's walkable faces at x,z
// (at most its 0.30 m rise above the feet) with no drop limit. The shared probe
// stops 3 m down, and CutHarry1 teleports to FallingHarryDest0 846 uu (~17 m)
// above the pit floor with nothing walkable in between.
inline bool SnareCastFloorBelow(const std::vector<CollisionTriangle>& triangles, const std::array<float, 3>& feet, float* floor) {
    return FindPropGroundBelowWithin(triangles, feet, std::numeric_limits<float>::infinity(), floor);
}
// Where a bound double is placed: on its floor within a 15 uu stair step,
// otherwise where it was asked to be (airborne; SnareCastGravity drops it).
inline std::array<float, 3> SnareCastSupport(const std::vector<CollisionTriangle>& triangles, const std::array<float, 3>& position) {
    float floor = 0;
    if (!SnareCastFloorBelow(triangles, position, &floor) || position[1] > floor + 15.0F * kMetersPerUnrealUnit) return position;
    return {position[0], floor, position[2]};
}
// One frame of zone gravity on a bound double. True with *fallen set while it
// is more than a stair step above its floor; otherwise it stands (fall reset).
inline bool SnareCastGravity(CutsceneTrack& track, const std::vector<CollisionTriangle>& triangles, float step, std::array<float, 3>* fallen) {
    float floor = 0;
    if (fallen == nullptr || !SnareCastFloorBelow(triangles, track.position, &floor) ||
        track.position[1] <= floor + 15.0F * kMetersPerUnrealUnit) { track.fall_mps = 0; return false; }
    *fallen = track.position;
    (*fallen)[1] = SnareCastFall(track, track.position[1], floor, step);
    return true;
}
