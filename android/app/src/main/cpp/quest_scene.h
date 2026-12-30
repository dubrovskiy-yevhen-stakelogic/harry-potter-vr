#pragma once

#include "hpvr/quest_gesture.h"
#include "hpvr/quest_spell_targets.h"
#include "hpvr/quest_view.h"
#include "hpvr/quest_vr_settings.h"
#include "hpvr/quest_performance.h"
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_map_events.h"  // MapEventEffect
#include "hpvr/quest_subtitles.h"

#include <vulkan/vulkan.h>

// Quidditch runtime glue (map 13, kMapQuidditch). On by
// default since CMake -DHPVR_ENABLE_QUIDDITCH_RUNTIME=OFF
// defines it to 0 and removes it from the build.
#ifndef HPVR_ENABLE_QUIDDITCH_RUNTIME
#define HPVR_ENABLE_QUIDDITCH_RUNTIME 1
#endif

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>

namespace hpvr::quest {

class QuestScene final {
public:
    QuestScene();
    ~QuestScene();

    QuestScene(const QuestScene&) = delete;
    QuestScene& operator=(const QuestScene&) = delete;

    [[nodiscard]] bool LoadFromOwnedData(
        const std::filesystem::path& data_root,const std::filesystem::path& save_root,unsigned map_id=0);
    bool ConsumeMapTransition(unsigned* map_id,ProgressSave* progress,unsigned* slot);
    void RestoreTransferredProgress(const ProgressSave& progress,unsigned slot);
    // The campaign state level select starts map_id with. False when the map has none.
    static bool LevelSelectProgress(unsigned map_id,ProgressSave* progress);
    void AbortMapTransition(const char* message);
    void Swap(QuestScene& other) noexcept;
    [[nodiscard]] bool CreateGpu(VkPhysicalDevice physical_device,
                                 VkDevice device,
                                 VkQueue queue,
                                 std::uint32_t queue_family,
                                 VkRenderPass render_pass,unsigned width,unsigned height,unsigned mirror_width,unsigned mirror_height,
                                 VkFormat color,VkFormat depth,unsigned frame_count);
    // New eye images: the reflection history takes their size. The GPU must be idle; a failure changes nothing.
    [[nodiscard]] bool ResizeReflections(unsigned width,unsigned height,VkFormat color,VkFormat depth);
    // eyes: view-projection of the left and the right eye. No frame may be in flight.
    void PrepareReflections(std::span<const Matrix4> eyes,unsigned width,unsigned height,bool active);
    void RecordReflections(VkCommandBuffer command,std::span<const Matrix4> eyes);
    bool ReflectionCaptureEnabled() const;
    void CaptureReflections(VkCommandBuffer command,VkImage color,VkImage depth,const Matrix4& matrix,unsigned width,unsigned height);
    VrSettings GetVrSettings() const;
    void SetSupportedRefreshRates(const std::vector<int>& rates);
    bool WantsGesture() const;
    bool GestureTargetLocked() const;
    bool VoiceCaptureAllowed() const;
    std::int32_t VoiceTarget(std::array<float,3>* point=nullptr) const;
    void SetVoiceStatus(unsigned status);
    bool DispatchVoiceCast(std::int32_t target,const std::array<float,3>& point,const ViewPose& wand);
    bool IsGestureLesson() const;
    unsigned LessonRound() const;
    void UpdateExitTracking(const ViewPose& local_head,const ViewPose& reference,bool valid);
    void ToggleVrMenu();
    bool VrMenuOpen() const;
    bool TakeRecenterRequest();  // RECENTER VIEW was chosen
    void SetPerformance(const PerformanceSnapshot& performance);
    // Rebuilds the main-menu error text; call only while the GPU is idle.
    void RefreshErrorNotice();
    void RecordFrontDraw(VkCommandBuffer command_buffer,const Matrix4& view_projection) const;
    void DestroyGpu();
    void RecordLightmapUpdates(VkCommandBuffer command);  // once per frame, before the eyes
    void RecordMirrorCapture(VkCommandBuffer command,const Matrix4& projection);
    void RecordMirrorComposite(VkCommandBuffer command,const Matrix4& projection,unsigned width,unsigned height) const;

    void RecordDraw(VkCommandBuffer command_buffer,
                    std::uint32_t width,
                    std::uint32_t height,
                    const std::array<float, 16>& view_projection,unsigned frame_slot) const;
    void RecordWandDraw(VkCommandBuffer command_buffer,
                        std::uint32_t width,
                        std::uint32_t height,
                        const std::array<float, 16>& wand_mvp,
                        const std::array<float, 4>& color_multiplier) const;
    void RecordGestureGuideDraw(
        VkCommandBuffer command_buffer,
        std::uint32_t width,
        std::uint32_t height,
        const std::array<float, 16>& view_projection,
        const GestureGuide& guide) const;
    // The particle vertices are the same for both eyes. uploaded: the GPU may already draw the first eye from them,
    // so they are not written again.
    void RecordSpellDraw(
        VkCommandBuffer command_buffer,
        std::uint32_t width,
        std::uint32_t height,
        const std::array<float, 16>& view_projection,bool uploaded=false) const;
    void SetWandDrawing(bool drawing);
    void UpdateBasicCast(const ViewPose& wand, bool tracked, bool held, float seconds);
    void UpdateJumpInput(bool held,float seconds);
    void ResetMovementContinuity();
    bool NeedsPhysicsTick() const;
    void UpdateHudPose(const ViewPose& head);
    void UpdatePlayerPose(const ViewPose& head,float yaw,const std::array<float,3>& capsule_center);
    void RecordHudDraw(VkCommandBuffer command_buffer,const Matrix4& view_projection) const;
    void RecordDeathFade(VkCommandBuffer command_buffer) const;
    void UpdateFrontEnd(const LocomotionInput& input,bool confirm,bool back,const ViewPose& head,float yaw,const vrmenu::Input* vr_input=nullptr);
    void UpdateFrontPresentation(const ViewPose& rendered_head,const ViewPose* cinematic_rig,bool first_person,bool recapture);
    bool ConsumePlayerPlacement(std::array<float,3>* position,float* yaw);
    bool ConsumePlayerTransport(std::array<float,3>* displacement);
    bool IsFrontEndVisible() const;
    [[nodiscard]] bool QuidditchBrakeOwnsB() const;  // quest_quidditch_brake.inl: B brakes, Menu pauses in a match
    bool IsWorldPaused() const;
    bool CanCast() const;
    GestureSpell ActiveGestureSpell() const;
    void Advance(float delta_seconds);
    void AdvanceCutscenePresentation(float seconds);  // fades and shot eye, after Advance
    void SetTrackingActive(bool active);
    void RejectLessonGesture();
    [[nodiscard]] bool ResolvePlayerMovement(
        const std::array<float, 3>& capsule_center,
        const std::array<float, 3>& requested_displacement,
        LocomotionMove* output) const;
    [[nodiscard]] bool ResolvePlayerMovementUnguarded(  // the resolver; ResolvePlayerMovement adds the wall-crossing guard
        const std::array<float, 3>& capsule_center,
        const std::array<float, 3>& requested_displacement,
        LocomotionMove* output) const;
    [[nodiscard]] bool DispatchFlipendo(const FlipendoEvent& event);
#ifdef HPVR_DEVELOPER_MAPS // desk bench (quest_bench_runtime.inl)
    bool BenchCast(GestureSpell spell,const ViewPose& wand,bool tracked);
    void BenchLearn(GestureSpell spell);
    void BenchSkip();
    // `play finale` (quest_flow_bench.inl): world walk direction (0..1), look target, Flipendo now.
    struct BenchIntent{bool aim=false,cast=false;std::array<float,3> move{},target{};};
    BenchIntent BenchPlayFinale(float step,const std::array<float,3>& body,bool fed);
    [[nodiscard]] bool BenchBossDefeated() const;  // `waitboss`
    [[nodiscard]] bool BenchCorridorActive() const;  // `waitboss corridor`
    void BenchEvent(const std::string& name);
#if defined(HPVR_PCVR)  // quest_bench_probes.inl: [hpvr.bench.pickup] each frame, `dump`
    void BenchProbeTick(float seconds);
    void BenchDump();
    void BenchFloors(const std::vector<std::array<float,2>>& points);  // quest_progress_bench.inl
    void BenchWalls(const std::array<float,3>& point,float r);  // quest_progress_bench.inl
    bool BenchNearestGnome(const std::array<float,3>& body,std::array<float,3>* target) const;  // `aim gnome`
    bool BenchNearestClass(const std::string& folded_class,const std::array<float,3>& body,std::array<float,3>* target) const;  // `aim class <cls>`
    void BenchSkipLevel(){SkipLevel();}      // `skiplevel`
    void BenchHealth(unsigned health);      // `health <n>` (quest_health_frog_bench.inl)
    void BenchFrogRoll(bool force);         // `frogroll force|retail`
    // `play chase` (quest_chase_bench.inl): look direction, sticks and buttons for the broom maps 9/13/21/26.
    struct BenchChaseIntent{bool active=false,boost=false,brake=false,grip=false,confirm=false;float forward=0,vertical=0,distance_m=0;
        std::array<float,3> from{},direction{0,0,-1};};
    BenchChaseIntent BenchPlayChase(float step);
    // `jumpto` (xr_vulkan_smoke.cpp + quest_chase_bench.inl): Harry's jump / ledge-grab state and air velocity.
    struct BenchJumpInfo{bool jump=false,climb=false;std::array<float,2> air{};float vy=0,gravity=10,air_accel=5,air_max=4,half_height=.8F;};
    [[nodiscard]] BenchJumpInfo BenchJumpState() const;
    bool BenchFloorAt(const std::array<float,3>& body,float* floor) const;  // collision floor under the capsule
    bool BenchMoverDelta(std::int32_t reference,std::array<float,3>* delta) const;  // mover travel from key 0
    [[nodiscard]] bool BenchMoverAway(std::int32_t reference) const;  // it has left key 0
    void BenchBeans(int count,bool set);  // quest_vendor_bench.inl `beans <n>` / `beans =<n>`
    // `waitguard` / `guardlog` (quest_guard_wait_bench.inl): where a sneak guard (Filch / Mrs Norris, folded object
    // name such as "sneaknorris1") is and what it is doing, as a player sees on screen. Read only.
    struct BenchGuardInfo{std::string name;std::array<float,3> scene{};std::string mode;bool active=false;};
    [[nodiscard]] std::vector<BenchGuardInfo> BenchGuards() const;
    [[nodiscard]] unsigned BenchHealthNow() const;  // [hpvr.bench.hurt]
    [[nodiscard]] float BenchPlantQuiet(const std::string& name) const;  // `waitguard A,B quiet <s> <timeout>`
    // `guards`, `guardlog`, `waitguard`: observation only, cloak maps 22/23.
    bool BenchGuardQuery(const std::string& name,std::array<float,3>* position,std::string* mode,bool* sees,const std::array<float,3>& body) const;
    void BenchGuards(const std::array<float,3>& body,bool active_only,bool points,const char* why);
    void BenchGuardTick(float seconds,const std::array<float,3>& body,float period);
#endif
#endif
    [[nodiscard]] bool IsCutscenePlaying() const;
    [[nodiscard]] bool GetCinematicCameraPosition(
        std::array<float, 3>* output) const;
    bool GetCinematicCameraPose(ViewPose* output,bool* first_person=nullptr) const;
    bool FirstPersonCutsceneEye(ViewPose* output) const;
    [[nodiscard]] float CutsceneBlackAlpha() const;
    [[nodiscard]] std::array<float,4> ScreenFade() const;
    [[nodiscard]] bool WorldFullyCovered() const;
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    // Scene-space dominant-hand aim, free-hand palm and buttons for the match.
    void UpdateQuidditchHands(const std::array<float,3>& aim,const std::array<float,3>& palm,
        bool palm_valid,bool grip,bool boost,bool brake);
    // black-quad alpha of the lift-off comfort fade.
    [[nodiscard]] float QuidditchFadeAlpha() const;
#endif
    // Controller pulse queued since the last call: amplitude 0..1 and seconds (0: none).
    [[nodiscard]] std::array<float,2> TakeHaptic();
    // free-hand pose (scene metres) and grip for the winged-key
    // catch, called from xr_vulkan_smoke.cpp with the off hand.
    void UpdateFlyKeysHands(const std::array<float,3>& free_hand,bool tracked,bool grip);

    [[nodiscard]] bool IsLoaded() const;
    [[nodiscard]] bool IsGpuReady() const;
    [[nodiscard]] std::uint32_t VertexCount() const;
    [[nodiscard]] std::uint32_t TextureLayerCount() const;
    [[nodiscard]] std::uint32_t WandVertexCount() const;
    [[nodiscard]] std::uint32_t CharacterCount() const;
    [[nodiscard]] std::uint32_t AnimationFrameCount() const;
    [[nodiscard]] std::uint32_t CurrentAnimationFrame() const;

private:
    void StartCharmsLesson(std::int32_t reference);
    void SubmitCharmsLesson(float score);
    void AdvanceCharms(float seconds);
    void UpdateCharmsWand(const std::array<float,3>& tip,const std::array<float,3>& direction,bool tracked,bool held);
    void StartBroomScene(const std::string& tag,unsigned phase);
    void BeginBroomTrial();
    void AdvanceBroom(float seconds);
    void DispatchBroomEvent(const std::string& event);
    void RestoreBroomProgress();
    void SaveBroomProgress();
    void RequestBroomTravel();
    bool ResolveBroomMovement(const std::array<float,3>& center,LocomotionMove* output) const;
    // Lev2_RemChase (quest_remchase_runtime.inl)
    void AdvanceRemChase(float seconds);
    bool ResolveRemChaseMovement(const std::array<float,3>& center,LocomotionMove* output) const;
    void RestartRemChase(bool start_intro=true);
    void RequestRemChaseTravel();
    void SaveRemChaseProgress();
    void RestoreRemChaseProgress();
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    void AdvanceQuidditch(float seconds);
    void DispatchQuidditchEvent(const std::string& event);
    bool ResolveQuidditchMovement(const std::array<float,3>& center,LocomotionMove* output) const;
    void StartQuidditchIntro(bool restart);
    // Lev3_Quid2 chapter (graph cutscene starts, exit travel).
    void DrainQuidditchEffects();
    void OnQuidditchChangeLevel(const std::string& map);
#endif
    // Lev5_FlyKeys (quest_flykeys_runtime.inl)
    void AdvanceFlyKeys(float seconds);
    bool ResolveFlyKeysMovement(const std::array<float,3>& center,LocomotionMove* output) const;
    void RestartFlyKeys();
    void RequestFlyKeysTravel();
    void SaveFlyKeysProgress();
    void RestoreFlyKeysProgress();
    // quest_audiohud_runtime.inl
    bool WorldAudioEffect(const MapEventEffect& effect);
    // A named one-shot: the gameplay clip list first, then world_audio::RuntimeEffectSounds.
    bool PlayNamedSound(std::string_view name,float volume,const std::array<float,3>* at=nullptr,float radius_m=0,float pitch=1);
    void SpeakSpellCast(GestureSpell spell,std::uint64_t serial); // PlayIncantateSound
    void PlayFrogCroaks(float before,float after);
    void PlayBlockLanding(std::int32_t reference,const std::array<float,3>& at);
    void AdvanceTrollChaseAnimation(float step);
    void AdvanceLevelHud(float seconds);
    void AdvanceBroomTrialVoice(float seconds,bool hit);
    void CollectLevelHud(std::vector<std::string>& keys) const;
    bool ShowWarnTrigger(std::int32_t reference);
    void AdvanceWarnTriggers();
    void ResumeLevelMusic();
    void RestartLevelMusic();
    void FlushFlightAudio(float seconds);
    void ResetMapZeroAudio();
    void DispatchMapZeroAudio(const std::string& tag);
    void AdvanceMapZeroAudio(float step);
    void BeginChallengeDeath(const char* reason) const;
    void AdvanceChallengeDeath(float step);
    void StartPickupFlight(std::int32_t actor_reference);
    std::int32_t FindChallengeSpellTarget(const std::array<float,3>& origin,const std::array<float,3>& direction,float* distance,
        std::array<float,3>* bounds_min=nullptr,std::array<float,3>* bounds_max=nullptr,
        std::optional<float> world_hit=std::nullopt) const;
    void LaunchChallengeSpell(const std::array<float,3>& origin,const std::array<float,3>& direction,const std::array<float,3>& tip,std::uint64_t serial);
    void AdvanceChallenge(float seconds);
#ifdef HPVR_DEVELOPER_MAPS
    void BenchLogImpact(std::int32_t target,const char* status) const;
#endif
    void PlayPreDungeonGnomeSound(const std::string& name,const std::array<float,3>& position);
    bool AdvanceChallengeCreatures(float step,const std::array<float,3>& body);
    // Creature director hooks (quest_creature_runtime.inl).
    bool ApplyCreatureSpell(std::int32_t reference,GestureSpell spell,const std::array<float,3>& body);
    bool TriggerCreatureActor(std::int32_t reference,const std::array<float,3>& body);
    bool AdvanceChallengeFire1(float step,const std::array<float,3>& body);
    void AdvanceLev3Intro(float seconds);
    bool AdvanceChallengeDungeon(float step,const std::array<float,3>& body);
    bool AdvanceChallengeDungeonB(float step,const std::array<float,3>& body);
    // troll chapter (quest_troll_runtime.inl).
    bool AdvanceTrollChapter(float step,const std::array<float,3>& body);
    bool ResolveTrollChaseMovement(const std::array<float,3>& capsule,std::array<float,3>& request,LocomotionMove* output) const;
    bool AdvanceChallengeSneak(float step,const std::array<float,3>& body);
    bool AdvanceChallengeFluffy(float step,const std::array<float,3>& body,bool released);
    bool AdvanceChallengeSnare(float step,const std::array<float,3>& body);
    // Wizard chess board (quest_chess_runtime.inl).
    bool AdvanceChallengeChess(float step,const std::array<float,3>& body);
    bool UpdateChessWand(const ViewPose& wand,bool tracked,bool held);
    bool ChessLocksPlayer() const;
    bool AdvanceChallengeFinale(float step,const std::array<float,3>& body);
    void StartChallengeScene(std::int32_t reference);
    // Leave for the map named by a retail exit (empty: the campaign table's
    // exit). On a shared exit an unshipped map ends the release with the end
    // notice; shipping it is a table change.
    void RequestLevelTravel(std::string_view stem);
    void SkipLevel(); // SKIP THIS LEVEL of the VR menu
    void QueueLevelTravel(const QuestMapDescriptor& target);
    void RebuildChallengeCollision();
    void RestoreCurrentProgress();
    void AdvanceIntroCutscene(float delta_seconds);
    void StartOpening();
    void StartRonEncounter();
    void StartTwinsEncounter();
    void StartJumpLesson(bool finish);
    void StartTwinsTransition(bool after_peeves);
    void StartStoryEncounter(unsigned index);
    void StartTutorialScene(bool reward);
    void MoveTwinsToNextRoom(bool finish=false);
    void SaveCheckpoint(bool authored=false);
    void SkipOpening();
    // subtitle / prompt overlay (quest_subtitle_runtime.inl).
    bool ShowSubtitle(subtitles::Channel channel,std::string_view text,float seconds,subtitles::Source source);
    bool ShowPrompt(std::string_view key,float seconds=subtitles::kPromptSeconds);
    void HidePrompt();
    void AdvanceSubtitles(float seconds);
    void RefreshSubtitlePanel();
    void RecordSubtitleDraw(VkCommandBuffer command_buffer,const Matrix4& view_projection) const;
    struct State;
    class MeshDraws;
    std::unique_ptr<State> state_;
};

}  // namespace hpvr::quest
