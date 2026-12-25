#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

namespace hpvr::quest {
inline constexpr unsigned kIntroductionMapId=0;
inline constexpr unsigned kFlipendoChallengeMapId=1;
inline constexpr unsigned kBroomstickTrainingMapId=2;
inline constexpr unsigned kCharmsTrainingMapId=3;
inline constexpr unsigned kHogwartsReturnMapId=4;
inline constexpr unsigned kHogwartsGroundsMapId=5;
// Name for id 8 (row 8 of kQuestMaps below).
inline constexpr unsigned kHogwartsFront2MapId=8;
inline constexpr unsigned kHogwartsFront3MapId=10; // Lev2_HogFront_3 (row 10)

// Consolidated campaign ids: the one place that names the campaign ids of maps
// 6-29. Ids are persisted in saves and the completed_maps bits: never renumber them. kQuestMaps
// rows 6-29 carry the same ids; static_asserts after the table check every name against its row.
inline constexpr unsigned kLev2IncAMapId=6;
inline constexpr unsigned kLev2IncBMapId=7;
inline constexpr unsigned kLev2HogFront2MapId=kHogwartsFront2MapId;
inline constexpr unsigned kLev2RemChaseMapId=9;
inline constexpr unsigned kLev2HogFront3MapId=10;
inline constexpr unsigned kLev2Fire2MapId=11;
inline constexpr unsigned kLev2Fire1MapId=12;
inline constexpr unsigned kLev2Quid1MapId=13;
inline constexpr unsigned kLev3IntroMapId=14;
inline constexpr unsigned kLev3LumosMapId=15;
inline constexpr unsigned kLev3PreDungeonMapId=16;
inline constexpr unsigned kLev3DungeonMapId=17;
inline constexpr unsigned kLev3DungeonBMapId=18;
inline constexpr unsigned kLev3PreTrollMapId=19;
inline constexpr unsigned kLev3TrollMapId=20;
inline constexpr unsigned kLev3Quid2MapId=21;
inline constexpr unsigned kLev4SneakMapId=22;
inline constexpr unsigned kLev4Sneak2MapId=23;
inline constexpr unsigned kLev5FluffyMapId=24;
inline constexpr unsigned kLev5SnareMapId=25;
inline constexpr unsigned kLev5FlyKeysMapId=26;
inline constexpr unsigned kLev5ChessMapId=27;
inline constexpr unsigned kLev5FinalMapId=28;
inline constexpr unsigned kSnapesOfficeMapId=29;
inline constexpr unsigned kLastCampaignMapId=kSnapesOfficeMapId;
static_assert(kLastCampaignMapId<30,"completed_maps holds one bit per campaign id");

// Capabilities of a campaign map. They replace predicates on literal map ids;
// a new map opts into a runtime by its table row, never by an id comparison.
enum QuestMapFlag : std::uint64_t {  // 64-bit: more than 32 flags
    kMapWalkingChallenge=1U<<0,  // Star HUD, challenge death rules (Flipendo/Charms challenges).
    kMapWalkingSpell=1U<<1,      // Free walking with the challenge runtime and spell casting.
    kMapCharmsSpells=1U<<2,      // Learned Alohomora and Wingardium gesture profiles.
    kMapBroom=1U<<3,             // Broom lesson runtime (Lev_Tut2).
    kMapGrounds=1U<<4,           // Grounds runtime: patrols, snails, tentacula, merchant, GROUNDS bank.
    kMapCharmsScene=1U<<5,       // Wingardium blocks, plates and mover attachments.
    kMapCastleRewards=1U<<6,     // Chests and SpawnThingy beans (repeat pickup ids).
    kMapReturnBattle=1U<<7,      // Peeves and Malfoy encounters (CHALLENGE_WORLD 5).
    kMapSharedExit=1U<<8,        // Exit through the shared exit with the end-notice fallback.
    kMapCarriesStarsIn=1U<<9,    // baseHarry.numStars travels in from the previous map (Inc_A -> Inc_B).
    kMapAutosaveOnArrival=1U<<10,// HPConsole.ChangeLevel: SaveSelectedSlot on the first tick of the map.
    kMapAuthoredMoverSounds=1U<<11,
    kMapAuthoredAmbientLoops=1U<<12,
    kMapGenericCast=1U<<13,      // Admit hub2/hog2/classroom NPCs wherever the map places them.
    kMapExitAwardsStars=1U<<14,  // Leaving awards ChallengePoints(stars) once (Flipendo Challenge).
    kMapExitCompletesLesson=1U<<15, // Leaving records all four Flipendo lesson passes (introduction).
    kMapRetailDispatcherDelays=1U<<16, // Dispatcher OutDelays only count non-empty OutEvents slots.
    kMapIncendioSpell=1U<<17,    // IncendioPattern profile (Lev2_Inc_A lesson overrides); cast once learned.
    kMapDeveloperPreview=1U<<18, // While unshipped, reachable only through the developer map switch. Stays on a row that ships (HasDeveloperPreviewRules).
    kMapPlacedStars=1U<<19,      // HProps.Star challenge stars are cooked as pickups (counts.stars; 0 = census).
    kMapSpellLesson=1U<<20,      // A placed SpellLearnTrigger runs a gesture lesson on a walking map (Sprout's Incendio).
    kMapCreatures=1U<<21,        // Generic plant and creature runtime: tentacula, spiky bushes, Devil's Snare, doxies.
    kMapGnomes=1U<<22,           // Tut1Gnome clips are restored and the gnome AI runs.
    kMapRemembrallChase=1U<<23,  // Broom chase runtime (BroomDraco, RemembrallReferee, BlockAll blockers).
    kMapFire1Runtime=1U<<24,     // fire1::Level: FireSeedPlant/seeds/triggers, boulders, FireCrabs, pain zones, mesh swaps.
    kMapQuidditch=1U<<25,        // QuidditchReferee match runtime (Lev2_Quid1; Lev3_Quid2 and FlyKeys reuse it).
    kMapLumosSpell=1U<<26,       // LumosPattern profile, @LUMOS voice; a SpellLearnTrigger here teaches Lumos.
    // Lev3_Dungeon/DungeonB gameplay layer (dungeon::Runtime): patrols, Baron,
    // ingredients, signed house points, TriggerWind/Light, class-proximity plates, bridge teleport.
    kMapDungeon=1U<<27,
    kMapPreTroll=1U<<28,         // Lev3_PreTroll: Ron follower soft gate, inert BumpOpenTimed doors (quest_troll_chapter.h).
    kMapTrollChase=1U<<29,       // Lev3_Troll: BossTrollChase, washroom boss and forced fast Flipendo (TrollChapter).
    kMapSneak=1U<<30,            // Invisibility cloak player plus Filch/Mrs Norris detection AI (Hub4 sneak classes).
    // kMapQuidditch (25) and kMapLumosSpell (26) are declared once, above.
    // Bits 31+ need the 64-bit flag type (QuestMapFlag is std::uint64_t). Flags are not persisted.
    // Hub5.Fluffy + HarryL502 flute fight (Lev5_fluffy).
    kMapFluffyBoss=1ULL<<31,
    // Lev5_Snare room director (DevilsSnareNew, SausageRollKid,
    // BossEncounterTrigger encounter mode, CT_Box pen).
    kMapSnareRoom=1ULL<<32,
    // Lev5_Final finale runtime: potion puzzle, Quirrell/Voldemort boss, mirror, columns.
    kMapFinale=1ULL<<33,
    // Hub5.ChessBoard wizard chess: pieces are cast, the board session drives Harry.
    kMapChessBoard=1ULL<<34,
    // HPMenu.TriggerReportCard fires only from its event, never on
    // touch. Lev2_Inc_B's TriggerReportCard0 keeps the Trigger collision in retail, so
    // walking into it before the StarsTrigger would skip Sprout's ending and points.
    kMapReportCardTriggerOnly=1ULL<<35,
    // Hog2.Snail patrols on the grounds walker controller without
    // the rest of the grounds runtime (no tentacula, merchant or opening scene):
    // a snails-only LoadGroundsMetadata and a trailing GROUNDS field in the
    // row's CHALLENGE_WORLD bank. Lev2_fire1 (row 12), whose tentacula belong
    // to the creature director. Never set on a kMapGrounds row.
    kMapGroundsSnails=1ULL<<36,
    // With kMapCreatures: the creature director runs only the placed creature
    // classes. Pain zones, SpecialEvent damage, BlockPlayer/BlockAll, patrol triggers, reroutes
    // and Trigger RepeatTriggerTime stay with the row's own controller (Lev3_Troll: TrollChapter
    // owns its fences and pain zones; only the Endgame alcove's Doxie1, FireCrab and
    // VenomousTent1 run on the director).
    kMapDirectorCreaturesOnly=1ULL<<37,
    // Hog2.Snail runs the grounds snail controller without the grounds runtime
    // (no patrol NPCs, tentacula, merchant, snail-trail texture or GROUNDS bank). Only standing
    // snails (no patrol) are admitted: they never move, so a checkpoint restarts them from the
    // authored placement, as retail saves no AI mid-state (Lev3_Troll's alcove Snail0).
    kMapStandaloneSnails=1ULL<<38,
    // Bit 40 is free. Retail cook rule of a creature row (changes its cook): Hub2.SpikyBush also
    // cooks a hidden SpikyBushNoThorns draw (skspikybushnothornsMesh, 'wither') that KillMaimDestroy
    // shows in place of the bush. Bit 46 is free.
    kMapBushWitherMesh=1ULL<<45,
    // HProps decorations collide as retail Actors: only an instance with bBlockPlayers
    // (HProps/baseProps/Decoration leave it False) blocks Harry, with its CollisionRadius /
    // CollisionHeight cylinder (baseProps 30/30), instead of the mesh triangles. Cook-time rule.
    kMapAuthoredPropBlocking=1ULL<<41,
    // Non-HProps mesh actors the retail renderer draws are cooked as props:
    // visible Engine.Light actors with DrawType Mesh (Lev2_Fire2's seven sklogMesh
    // logs) and HPModels classes extending Engine.Actor (HagridHutRock). Collision is
    // per instance: the class defaults leave bCollideActors/bBlockPlayers False, so an
    // actor is solid only when it serializes both True (the 7 logs and HagridHutRock6).
    kMapAmbientPatrol=1ULL<<40,  // bFollowPatrolPoints extras walk their PatrolPoint loops (LoadPatrolWalkers).
    kMapAuthoredMeshActors=1ULL<<42,
    // Lev3_Lumos retail rules: the tut3Peeves (InitialState waitforTriggerLumos) arena
    // fight runs on the map-4 peeves::Battle (cast, routes, apples, voices, HUD).
    kMapLumosChallenge=1ULL<<43,
    // Snapes_Office: cutscene-only ending map. Spectator (no locomotion,
    // casting or pickups), the jelly-bean barrage, cutscene fades, and StoryBook 16
    // = FEBook.EndGame (folio -> credits -> main menu) instead of a map exit.
    // TriggerChangeActorMesh targets also cook their swap meshes as hidden draws.
    kMapActorMeshSwaps=1ULL<<49,
    kMapEndingScene=1ULL<<44,
    // Mirror of Erised: PF_Mirrored face (Lev4_Sneak2) or WarpZoneInfo pair (Lev5_Final).
    kMapErisedMirror=1ULL<<46,
    // Engine.BlockAll / BlockPlayer actors stop Harry as analytic volumes
    // (quest_block_volumes.h). Rows whose controller already owns them stay without the flag:
    // 6, 7, 12, 15 (creature director), 8, 10, 18 (triangle fences), 9, 13, 19-21, 24-27.
    // Row 16 keeps its 27 BlockAll fences and takes only its BlockPlayer from here.
    kMapBlockVolumes=1ULL<<47,
};
// How a map's collected pickups are banked when Harry leaves it. Kept per map
// because the shipped exits count them differently and saves depend on it.
enum class TravelBeanRule : std::uint8_t {
    all_collected,          // Every collected reference (introduction).
    collected_except_stars, // Collected references minus challenge stars (Flipendo Challenge).
    pickups_except_cards,   // Every collected pickup except wizard cards (broom lesson).
    bean_pickups,           // Collected kind-0 bean pickups only (castle maps and later).
};
// Owned-data counts the loaders validate. Zero means "take the census count".
struct QuestMapCensusCounts {
    unsigned challenge_scenes=0,charms_blocks=0,grounds_snails=0,grounds_plants=0,merchant_price=0,stars=0;
    // Scene texture-layer budget (BSP, props, movers,
    // characters) left for the frontend's ~83 layers + 2 inside the shared 256.
    // 0 = no per-map budget. A budget also shares pixel-identical prop layers
    // and leaves uncast, Event-less background students out once it is reached.
    unsigned scene_texture_layers=0;
    // A grounds map without an opening scene sets this false.
    bool grounds_opening_scene=true;
};

struct QuestMapDescriptor {
    unsigned id;
    std::string_view package_path;
    std::string_view menu_title;
    std::string_view objective_key;
    unsigned maximum_quest_stage;
    std::string_view next_stem; // Retail exit (ChangeLevel / TriggerChangeLevel) of this map.
    unsigned dobby_index;       // Dobby.int n_/title_/objective_/secret_ index.
    std::int32_t harry_actor;   // Placed Harry export; 0 resolves the placed harrypotter.harry from the census.
    std::uint64_t flags;  // QuestMapFlag bits
    TravelBeanRule bean_rule;
    QuestMapCensusCounts counts;
    bool shipped;               // Playable in this release (menus, level select, travel, saves).
};

// Campaign release switch. Maps 0-5 always ship; maps 6-29 (Lev2_Inc_A .. Snapes_Office)
// ship together when this is true. The CMake option HPVR_SHIP_CAMPAIGN (default ON; host and
// PCVR: src/quest/CMakeLists.txt, Android: android/app/src/main/cpp/CMakeLists.txt) always
// defines it to 0 or 1; the fallback below only serves a compiler run outside CMake.
#ifndef HPVR_SHIP_CAMPAIGN
#define HPVR_SHIP_CAMPAIGN 1
#endif
inline constexpr bool kShipFullCampaign=HPVR_SHIP_CAMPAIGN!=0;
// Maps 0-5 predate the per-map world-fx, pauseanim-clip and mover-fallback rules. They keep their
// own rules (and cook bytes); every later row uses the new ones, shipped or not. Use this, not
// IsShippedQuestMap, for "one of maps 0-5".
inline constexpr unsigned kLastChapterOneMapId=5;    // Lev2_HogFront
constexpr bool UsesChapterOneRules(unsigned id){return id<=kLastChapterOneMapId;}

inline constexpr std::uint64_t kCampaign=kMapSharedExit|kMapAutosaveOnArrival|kMapRetailDispatcherDelays;
// Castle walking maps from Lev2_Inc_A on also carry Incendio. Map 5's
// tentacula stay hazards: Incendio is taught on the next map.
inline constexpr std::uint64_t kCastleWalk=kCampaign|kMapWalkingSpell|kMapCharmsSpells|kMapCastleRewards|kMapGenericCast|kMapIncendioSpell;
// IDs are persisted in saves and cooked-scene envelopes and follow the retail
// campaign order. Never reorder or renumber them. Rows 6-29 ship with kShipFullCampaign;
// without it menus, level select, travel and saves ignore them.
inline constexpr std::array<QuestMapDescriptor,30> kQuestMaps{{  // all 30 ids declared
    {kIntroductionMapId,"Maps/Lev_Tut1.unr","HOGWARTS INTRODUCTION","objective_01=",23,"lev_tut1b",1,603,
        kMapExitCompletesLesson|kMapBlockVolumes,TravelBeanRule::all_collected,{},true},
    {kFlipendoChallengeMapId,"Maps/Lev_Tut1b.unr","FLIPENDO CHALLENGE","objective_03=",64,"lev_tut2",3,1102,
        kMapWalkingChallenge|kMapWalkingSpell|kMapExitAwardsStars|kMapPlacedStars|kMapGnomes|kMapBlockVolumes,TravelBeanRule::collected_except_stars,{15,0,0,0,0,8},true},
    {kBroomstickTrainingMapId,"Maps/Lev_Tut2.unr","BROOMSTICK TRAINING","objective_04=",64,"lev_tut3",4,75,
        kMapBroom|kMapBlockVolumes,TravelBeanRule::pickups_except_cards,{14},true},
    {kCharmsTrainingMapId,"Maps/Lev_Tut3.unr","CHARMS TRAINING","objective_05=",64,"lev_tut3b",5,346,
        kMapWalkingChallenge|kMapWalkingSpell|kMapCharmsSpells|kMapCharmsScene|kMapCastleRewards|kMapPlacedStars|kMapSpellLesson|kMapGnomes|kMapBlockVolumes,TravelBeanRule::bean_pickups,{23,7,0,0,0,6},true},
    {kHogwartsReturnMapId,"Maps/Lev_Tut3b.unr","RETURN TO HOGWARTS","objective_07=",64,"lev2_hogfront",7,75,
        kMapWalkingSpell|kMapCharmsSpells|kMapCastleRewards|kMapReturnBattle|kMapAmbientPatrol|kMapBlockVolumes,TravelBeanRule::bean_pickups,{16},true},
    {kHogwartsGroundsMapId,"Maps/Lev2_HogFront.unr","HOGWARTS GROUNDS","objective_08=",64,"lev2_inc_a",8,277,
        kMapWalkingSpell|kMapCharmsSpells|kMapCharmsScene|kMapCastleRewards|kMapGrounds|kMapSharedExit|kMapAuthoredMoverSounds|kMapAuthoredAmbientLoops|kMapGnomes|kMapBlockVolumes,
        TravelBeanRule::bean_pickups,{6,1,6,28,25},true},
    // Lev2_Inc_A: campaign row.
    // 9 cutscenes, 3 Wingardium blocks, 8 tentacula, 5 stars.
    {6,"Maps/Lev2_Inc_A.unr","HERBOLOGY CLASS","objective_09=",64,"lev2_inc_b",9,748,
        kCastleWalk|kMapDeveloperPreview|kMapPlacedStars|kMapSpellLesson|kMapCreatures|kMapCharmsScene|kMapGnomes|kMapAuthoredMoverSounds|
        kMapBushWitherMesh,TravelBeanRule::bean_pickups,{9,3,0,8,0,5},kShipFullCampaign},
    // Lev2_Inc_B: campaign row. 9 cutscenes, 3 stars (6/8 thresholds need Inc_A's carried 5), 39
    // tentacula, 2 gnomes.
    {7,"Maps/Lev2_Inc_B.unr","INCENDIO CHALLENGE","objective_10=",64,"lev2_hogfront_2",10,748,
        kCastleWalk|kMapWalkingChallenge|kMapCarriesStarsIn|kMapDeveloperPreview|kMapPlacedStars|kMapCreatures|kMapGnomes|kMapReportCardTriggerOnly|
        kMapBushWitherMesh,
        TravelBeanRule::bean_pickups,{9,0,0,39,0,3},kShipFullCampaign},
    // Lev2_HogFront_2: campaign row on the grounds runtime (grounds-lite: no snail, tentacula,
    // merchant or Wingardium block); 4 cutscenes.
    {8,"Maps/Lev2_HogFront_2.unr","HOGWARTS FRONT","objective_12=",64,"lev2_remchase",12,210,
        kCastleWalk|kMapGrounds|kMapCharmsScene|kMapDeveloperPreview,TravelBeanRule::bean_pickups,{4},kShipFullCampaign},
    // Lev2_RemChase: campaign row.
    // BroomHarry chase with 2 cutscenes (Intro, Win); no placed harrypotter.harry.
    {9,"Maps/Lev2_RemChase.unr","REMEMBRALL CHASE","objective_13=",64,"lev2_hogfront_3",13,0,
        kCampaign|kMapDeveloperPreview|kMapRemembrallChase|kMapAuthoredAmbientLoops,TravelBeanRule::bean_pickups,{2},kShipFullCampaign},  // 3x AMB_outside1 + 2x AMB_cave_nl
    // Lev2_HogFront_3: campaign row. HF2's grounds-lite runtime (no merchant, snails or plants); 3
    // cutscenes (CutScene2 is dead and dropped after load); Harry is the placed harry0 #244.
    {10,"Maps/Lev2_HogFront_3.unr","HOGWARTS FRONT II","objective_14=",64,"lev2_fire2",14,244,
        kCastleWalk|kMapGrounds|kMapDeveloperPreview|kMapAuthoredPropBlocking,TravelBeanRule::bean_pickups,{3,0,0,0,0},kShipFullCampaign},
    // Lev2_Fire2: campaign row. Snails/tentacula run the grounds controllers (12/10, no merchant) and
    // bushes/doxies/crab/rolllog run Fire2Runtime from the scene loader, so the row is not
    // kMapGrounds.
    {11,"Maps/Lev2_Fire2.unr","FOREST EDGE","objective_15=",64,"lev2_fire1",15,397,
        kCastleWalk|kMapDeveloperPreview|kMapAuthoredMeshActors|kMapBlockVolumes|kMapBushWitherMesh,TravelBeanRule::bean_pickups,{0,0,12,10,0,0},kShipFullCampaign},
    // Lev2_fire1: campaign row.
    // 7 FireSeedPlants, 6 boulders, 2 FireCrabs, 17 tentacula, 3 doxies, 60 BlockAll;
    // exit NorbertHatchCutscene -> Lev2_Quid1.
    // Its 9 Hog2.Snail patrols run the grounds walkers (kMapGroundsSnails,
    // counts.grounds_snails=9; the snails-only load ignores the plant count).
    {12,"Maps/Lev2_fire1.unr","FIRESEED CAVES","objective_16=",64,"lev2_quid1",16,1076,
        kCastleWalk|kMapDeveloperPreview|kMapCreatures|kMapFire1Runtime|kMapAuthoredMoverSounds|kMapGroundsSnails|kMapAuthoredMeshActors|kMapActorMeshSwaps,TravelBeanRule::bean_pickups,{0,0,9},kShipFullCampaign},
    // Lev2_Quid1: campaign row. 2 cutscenes (CutScene0 intro bLevelLoadStarts, CutScene1 Tag End ->
    // ChangeLevel lev3_intro).
    // kMapAuthoredAmbientLoops: the 26 Hub2.QuidditchCrowd AMB_crowd_loop1_mono
    // loops play positionally.
    {13,"Maps/Lev2_Quid1.unr","QUIDDITCH 1","objective_17=",64,"lev3_intro",17,0,
        kCampaign|kMapDeveloperPreview|kMapQuidditch|kMapAuthoredAmbientLoops,TravelBeanRule::bean_pickups,{2},kShipFullCampaign},
    // Rows 14-29: menu_title is the row label and must stay distinct (level
    // select, quest_level_select.h): the hpmenu.int title_* names repeat, so rows 14, 16, 19 and 20
    // use their own labels (LUMOS LESSON, TO THE DUNGEONS, FIND HERMIONE, TROLL BATTLE). The owned
    // titles (HOGWARTS MAIN ENTRANCE, FIRST FLOOR LANDING, CORRIDOR TO THE GIRLS' WASHROOM) come from
    // LookupLevelText and the per-map kMenuTitle constants.
    // Lev3_Intro, campaign row. Quirrell's Lumos lesson (SpellLearnTrigger0) is the only lesson; its
    // CUTFLIPBEGIN Event plays CutScene4, whose ChangeLevel Lev3_Lumos.unr is the exit. 7 cutscenes;
    // no stars, no Wingardium blocks (0 = census). Harry 0 resolves harry0 from the census.
    {kLev3IntroMapId,"Maps/Lev3_Intro.unr","LUMOS LESSON","objective_18=",64,"lev3_lumos",18,0,
        kCastleWalk|kMapDeveloperPreview|kMapSpellLesson|kMapCharmsScene|kMapLumosSpell|kMapGnomes|kMapAmbientPatrol|kMapBlockVolumes,
        TravelBeanRule::bean_pickups,{7,0,0,0,25,0,240},kShipFullCampaign},  // 240 scene layers: all 40 extras fit
    // Lev3_Lumos: campaign row. 10 gargoyle reveals, 15 LumosPlatform shimmers, 7 stars with StarsTrigger1 (6/5 ->
    // 20/10/5 points), Wingardium blocks, 2 Doxie1. Exit TriggerReportCard -> TriggerChangeLevel0 lev3_predungeon (id
    // 16).
    {15,"Maps/Lev3_Lumos.unr","LUMOS CHALLENGE","objective_20=",64,"lev3_predungeon",20,0,
        kCastleWalk|kMapLumosSpell|kMapDeveloperPreview|kMapWalkingChallenge|kMapPlacedStars|kMapCharmsScene|kMapCreatures|kMapLumosChallenge,
        TravelBeanRule::bean_pickups,{0,0,0,0,0,7},kShipFullCampaign},
    // Lev3_PreDungeon: campaign row.
    // 6 challenge scenes (CutScene5 level-load walk-in), Fred sale, 2 hiding gnomes,
    // 3 patrolling students; exit CutScene4 ChangeLevel Lev3_Dungeon (id 17).
    {16,"Maps/Lev3_PreDungeon.unr","TO THE DUNGEONS","objective_21=",64,"lev3_dungeon",21,0,
        kCastleWalk|kMapDeveloperPreview|kMapGnomes|kMapLumosSpell|kMapBlockVolumes,TravelBeanRule::bean_pickups,{},kShipFullCampaign},  // kMapLumosSpell (rows 14-29)
    // kMapLumosSpell on every row from 14 (Lumos is learned on Lev3_Intro, so every later row loads
    // its profile; quest_lumos_tests expects 14..29).
    // Lev3_Dungeon: campaign row.
    // Snape's lesson, ingredient errand, bridge collapse, 3blockroom, Baron hall,
    // gnome room, Wingardium plates; exit CutScene5 -> lev3_dungeonb (18).
    {17,"Maps/Lev3_Dungeon.unr","POTIONS LESSON","objective_22=",64,"lev3_dungeonb",22,0,
        kCastleWalk|kMapDeveloperPreview|kMapPlacedStars|kMapCharmsScene|kMapGnomes|kMapAuthoredMoverSounds|kMapDungeon|kMapLumosSpell|kMapBlockVolumes,
        TravelBeanRule::bean_pickups,{10,2,0,0,0,2},kShipFullCampaign},  // 10 CutScenes, 2 WingardiumBlocks, Star2/Star3
    // Lev3_DungeonB: campaign row.
    // 7 cutscenes, 1 Star, 2 Bloody Barons (dungeonb::Director, enabled by the
    // census, not by a flag). Exit CutScene1 ChangeLevel Lev3_PreTroll.
    {18,"Maps/Lev3_DungeonB.unr","POTIONS CHALLENGE","objective_23=",64,"lev3_pretroll",23,0,
        kCastleWalk|kMapDeveloperPreview|kMapPlacedStars|kMapLumosSpell,TravelBeanRule::bean_pickups,{7,0,0,0,0,1},kShipFullCampaign},
    // Troll chapter: campaign rows. Lev3_PreTroll follows Ron to the main entrance; Lev3_Troll is the
    // chase and the washroom fight. Harry resolves from the census (harry_actor 0).
    {19,"Maps/Lev3_PreTroll.unr","FIND HERMIONE","objective_24=",64,"lev3_troll",24,0,
        kCastleWalk|kMapDeveloperPreview|kMapPreTroll|kMapLumosSpell,TravelBeanRule::bean_pickups,{},kShipFullCampaign},
    {20,"Maps/Lev3_Troll.unr","TROLL BATTLE","objective_25=",64,"lev3_quid2",25,0,
        kCastleWalk|kMapDeveloperPreview|kMapTrollChase|kMapLumosSpell|
        kMapCreatures|kMapDirectorCreaturesOnly|kMapStandaloneSnails|kMapAuthoredMeshActors,  // Endgame alcove creatures (cook 3)
        TravelBeanRule::bean_pickups,{},kShipFullCampaign},
    // Lev3_Quid2: campaign row.
    // 5 cutscenes (Intro storybook, QuidIntro, End, HagridHutCut, CommonRoomCut);
    // the exit is CommonRoomCut `ChangeLevel Lev4_Sneak`. No placed Harry (broom pawn).
    {21,"Maps/Lev3_Quid2.unr","QUIDDITCH 2","objective_27=",64,"lev4_sneak",27,0,
        kCampaign|kMapDeveloperPreview|kMapQuidditch|kMapLumosSpell,TravelBeanRule::bean_pickups,{5},kShipFullCampaign},
    // Lev4_Sneak / Lev4_Sneak2: campaign rows. Player pawn Hub4.InvisibleHarry0 (exports 291 / 484),
    // cloaked on arrival; 18 / 29 cutscenes; no stars. 23 shares the tower top with 22 and adds 4
    // Wingardium blocks (room 4 weights). Exits: 22 CutScene17 ChangeLevel
    // Lev4_Sneak2, 23 CutScene0 ChangeLevel Lev5_Fluffy.
    {kLev4SneakMapId,"Maps/Lev4_Sneak.unr","SNEAK UP TO THE TOWER","objective_28=",64,"lev4_sneak2",28,291,
        kCastleWalk|kMapDeveloperPreview|kMapSneak|kMapLumosSpell|kMapAuthoredMoverSounds|kMapBlockVolumes,
        TravelBeanRule::bean_pickups,{18},kShipFullCampaign},
    // kMapCharmsScene: the 4 room-4 WingardiumBlocks (room4_blockplat1..4) levitate onto their
    // ClassProximity plates (Trigger3/5/6/7); without them the weight puzzle and the exit are unreachable.
    {kLev4Sneak2MapId,"Maps/Lev4_Sneak2.unr","SNEAK DOWN FROM THE TOWER","objective_29=",64,"lev5_fluffy",29,484,
        kCastleWalk|kMapDeveloperPreview|kMapSneak|kMapLumosSpell|kMapAuthoredMoverSounds|kMapCharmsScene|kMapAuthoredMeshActors|kMapErisedMirror|kMapBlockVolumes,
        TravelBeanRule::bean_pickups,{29,4},kShipFullCampaign},
    // Rows 24-29 (maps 24-28 developer previews, row 29 exits to "startup"), each with kMapLumosSpell like
    // rows 14-23.
    // Lev5_fluffy: campaign row. Placed player is HarryL0 (hub5.harryl502, export 480); 7 cutscenes; exit
    // FluffySleep -> CutScene3 `ChangeLevel Lev5_snare.unr`.
    {24,"Maps/Lev5_fluffy.unr","THE FORBIDDEN CORRIDOR","objective_31=",64,"lev5_snare",31,480,
        kCastleWalk|kMapDeveloperPreview|kMapFluffyBoss|kMapLumosSpell,TravelBeanRule::bean_pickups,{7},kShipFullCampaign},
    // Lev5_Snare: campaign row.
    // CutScene0 (level load, falling Harry) starts the 5 DevilsSnareNew; 5
    // Incendio hits on each SausageRollKid fire EndCutScene -> Dispatcher0 ->
    // CutScene2 `ChangeLevel Lev5_FlyKeys`. Placed Harry0 from the census.
    {25,"Maps/Lev5_Snare.unr","THE DEVIL'S SNARE","objective_32=",64,"lev5_flykeys",32,0,
        kCastleWalk|kMapDeveloperPreview|kMapSnareRoom|kMapLumosSpell,TravelBeanRule::bean_pickups,{2},kShipFullCampaign},
    // Lev5_FlyKeys: campaign row.
    // Broom map: FlyingKeyReferee intro/fail/win (3 cutscenes), FlyingKey + 5
    // AngryKeys, Exitdoors; Harry is the placed BroomHarry (census). No pickups
    // and no savepoint. Exit CutScene4 `ChangeLevel Lev5_chess` (id 27).
    {26,"Maps/Lev5_FlyKeys.unr","THE WINGED KEYS","objective_33=",64,"lev5_chess",33,0,
        kCampaign|kMapDeveloperPreview|kMapLumosSpell,TravelBeanRule::bean_pickups,{3},kShipFullCampaign},
    // Lev5_Chess: campaign row. ChessBoard0 Event ExitCutscene -> CutScene2 `changelevel lev5_final`.
    // No spells; the board session locks Harry.
    {27,"Maps/Lev5_Chess.unr","THE CHESS GAME","objective_34=",64,"lev5_final",34,0,
        kCampaign|kMapWalkingSpell|kMapGenericCast|kMapDeveloperPreview|kMapChessBoard|kMapLumosSpell,TravelBeanRule::bean_pickups,{},kShipFullCampaign},
    // Lev5_Final: campaign row.
    // Potion puzzle, BossQuirrelFlip corridor, mirror arena and Voldemort; the
    // exit is CutScene17 -> StoryBook 6 -> TriggerChangeLevel1 snapes_office.
    {28,"Maps/Lev5_Final.unr","THE FINAL ENCOUNTER","objective_36=",64,"snapes_office",36,0,
        kCastleWalk|kMapDeveloperPreview|kMapFinale|kMapLumosSpell|kMapErisedMirror|kMapBlockVolumes|kMapActorMeshSwaps,TravelBeanRule::bean_pickups,{18},kShipFullCampaign},
    // Snapes_Office ends the game (EndGame folio -> credits): no next map, and
    // no objective_38 in hpmenu.int: an empty key shows no objective and no arrival panel.
    // campaign row: the walking runtime plays CutScene1/CutScene2 (2 scenes pinned) with Harry0 #448
    // parked off stage; kMapEndingScene makes it a spectator map; kMapCastleRewards cooks the 40
    // SpawnThingy bean meshes the barrage draws (never as pickups); kMapGenericCast admits Fred;
    // kMapAuthoredMoverSounds loads SnapeDoor's wood_door and the cabinet doors' troll_landing cues.
    {29,"Maps/Snapes_Office.unr","THE END","",64,"",38,448,
        kCampaign|kMapWalkingSpell|kMapGenericCast|kMapCastleRewards|kMapDeveloperPreview|kMapEndingScene|kMapAuthoredMoverSounds|kMapLumosSpell,
        TravelBeanRule::bean_pickups,{2},kShipFullCampaign},
}};

constexpr const QuestMapDescriptor* FindQuestMap(unsigned id){
    for(const auto& map:kQuestMaps)if(map.id==id)return &map;
    return nullptr;
}
// Declared in the campaign table (cook, fingerprint and stem lookups).
constexpr bool IsSupportedQuestMap(unsigned id){return FindQuestMap(id)!=nullptr;}
// A map that this build can travel into, select and save.
constexpr bool IsShippedQuestMap(unsigned id){const auto* map=FindQuestMap(id);return map&&map->shipped;}
constexpr unsigned CountShippedQuestMaps(){unsigned n=0;for(const auto& map:kQuestMaps)n+=map.shipped?1U:0U;return n;}
constexpr unsigned HighestShippedQuestMap(){unsigned n=0;for(const auto& map:kQuestMaps)if(map.shipped&&map.id>n)n=map.id;return n;}
// Highest shipped id + 1. Shipped ids need not be contiguous: menus list
// ShippedQuestMapAt(0 .. kShippedQuestMapCount-1).
inline constexpr unsigned kPlayableQuestMapCount=HighestShippedQuestMap()+1;
inline constexpr unsigned kShippedQuestMapCount=CountShippedQuestMaps();
constexpr const QuestMapDescriptor* ShippedQuestMapAt(unsigned index){
    for(const auto& map:kQuestMaps)if(map.shipped&&index--==0)return &map;
    return nullptr;
}
static_assert(kPlayableQuestMapCount<=kQuestMaps.size()&&kShippedQuestMapCount<=kPlayableQuestMapCount);
static_assert(kQuestMaps.size()<=30,"completed_maps holds 30 map bits");
constexpr bool ValidQuestMapTable(){
    for(unsigned i=0;i<kQuestMaps.size();++i)if(kQuestMaps[i].id!=i)return false;
    return true;
}
static_assert(ValidQuestMapTable(),"campaign ids are the table order");
// One switch ships rows 6-29 together; rows 0-5 never depend on it.
constexpr bool ValidCampaignSwitch(){
    for(const auto& map:kQuestMaps){
        if(map.shipped!=(UsesChapterOneRules(map.id)||kShipFullCampaign))return false;
        if(!UsesChapterOneRules(map.id)&&!(map.flags&kMapDeveloperPreview))return false;
    }
    return true;
}
static_assert(ValidCampaignSwitch(),"maps 0-5 ship; maps 6-29 ship exactly with kShipFullCampaign");
static_assert(kPlayableQuestMapCount==(kShipFullCampaign?kQuestMaps.size():kLastChapterOneMapId+1),"menus end at map 5 or map 29");

// Developer map switch: debug APKs read debug.hpvr.developer_maps=1 at start-up
// and the cook tool takes --developer. It only ever adds kMapDeveloperPreview
// rows; with it off (every release flow) menus, travel and saves are unchanged.
inline std::atomic<bool>& DeveloperQuestMapSwitch(){static std::atomic<bool> enabled{false};return enabled;}
inline void SetDeveloperQuestMaps(bool enabled){DeveloperQuestMapSwitch().store(enabled,std::memory_order_relaxed);}
inline bool DeveloperQuestMapsEnabled(){return DeveloperQuestMapSwitch().load(std::memory_order_relaxed);}
// False for a shipped row even though it keeps kMapDeveloperPreview.
// HasDeveloperPreviewRules asks for the flag alone: loader leniencies of a row that
// was brought up as a preview, which must not switch off when the row ships.
constexpr bool IsDeveloperPreviewMap(unsigned id){const auto* map=FindQuestMap(id);return map&&!map->shipped&&(map->flags&kMapDeveloperPreview);}
constexpr bool HasDeveloperPreviewRules(unsigned id){const auto* map=FindQuestMap(id);return map&&(map->flags&kMapDeveloperPreview);}
// Shipped, or a developer preview while the developer switch is on. Use this
// (not IsShippedQuestMap) wherever a map is entered, listed or saved.
inline bool IsReachableQuestMap(unsigned id){return IsShippedQuestMap(id)||(IsDeveloperPreviewMap(id)&&DeveloperQuestMapsEnabled());}
inline unsigned ReachableQuestMapCount(){unsigned n=0;for(const auto& map:kQuestMaps)n+=IsReachableQuestMap(map.id)?1U:0U;return n;}
// Menu order: ids ascending, so a preview map lists after the shipped map before it.
inline const QuestMapDescriptor* ReachableQuestMapAt(unsigned index){
    for(const auto& map:kQuestMaps)if(IsReachableQuestMap(map.id)&&index--==0)return &map;
    return nullptr;
}

constexpr bool HasQuestMapFlag(unsigned id,std::uint64_t flag){const auto* map=FindQuestMap(id);return map&&(map->flags&flag)==flag;}
// "Maps/Lev2_HogFront.unr", "Lev2_Inc_A" and "lev2_inc_a.unr " all become "lev2_inc_a".
inline std::string QuestLevelStem(std::string_view name){
    while(!name.empty()&&(name.back()==' '||name.back()=='\t'||name.back()=='\r'))name.remove_suffix(1);
    // A leading blank is folded too.
    while(!name.empty()&&(name.front()==' '||name.front()=='\t'))name.remove_prefix(1);
    if(const auto slash=name.find_last_of("/\\");slash!=std::string_view::npos)name.remove_prefix(slash+1);
    while(!name.empty()&&(name.front()==' '||name.front()=='\t'))name.remove_prefix(1); // / map-8 " Lev2_RemChase.unr " (after the folder, so "Maps/ x" trims too)
    std::string stem(name);
    for(auto& c:stem)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
    if(stem.size()>4&&stem.ends_with(".unr"))stem.resize(stem.size()-4);
    return stem;
}
// Every declared map, shipped or not; callers decide with IsShippedQuestMap.
inline const QuestMapDescriptor* FindQuestMapByStem(std::string_view name){
    const auto stem=QuestLevelStem(name);
    for(const auto& map:kQuestMaps)if(QuestLevelStem(map.package_path)==stem)return &map;
    return nullptr;
}
// Exits handled by the shared RequestLevelTravel path with the end-notice fallback.
constexpr bool UsesSharedLevelExit(unsigned id){return HasQuestMapFlag(id,kMapSharedExit);}
constexpr bool IsWalkingChallenge(unsigned id){return HasQuestMapFlag(id,kMapWalkingChallenge);}
// StarsTrigger.Touch pays house points in the challenge runtime,
// except where the exit awards the stars (map 1) or the charms runtime does (map 3).
constexpr bool StarsTriggerAwardsHousePoints(unsigned){return true;}  // retail pays at the touch on every map
// On rows 1 and 3 StarsTrigger0 pays and its reference in activated_events tells the exit so; a
// save from an older build that touched it still pays at the exit.
constexpr std::int32_t ExitStarsTrigger(unsigned id){return id==kFlipendoChallengeMapId?5628:id==kCharmsTrainingMapId?2019:0;}
constexpr bool HasCharmsSpellProfiles(unsigned id){return HasQuestMapFlag(id,kMapCharmsSpells);}
// Loads the Incendio gesture profile, voice keyword and target reactions.
// Casting additionally requires lesson_best[kIncendioLesson].
constexpr bool HasIncendioSpellProfile(unsigned id){return HasQuestMapFlag(id,kMapIncendioSpell);}
constexpr bool IsWalkingSpellMap(unsigned id){return HasQuestMapFlag(id,kMapWalkingSpell);}
constexpr bool IsBroomMap(unsigned id){return HasQuestMapFlag(id,kMapBroom);}
constexpr bool HasGroundsRuntime(unsigned id){return HasQuestMapFlag(id,kMapGrounds);}
constexpr bool HasCharmsScene(unsigned id){return HasQuestMapFlag(id,kMapCharmsScene);}
constexpr bool HasCastleRewards(unsigned id){return HasQuestMapFlag(id,kMapCastleRewards);}
constexpr bool HasErisedMirror(unsigned id){return HasQuestMapFlag(id,kMapErisedMirror);}
constexpr bool HasReturnBattle(unsigned id){return HasQuestMapFlag(id,kMapReturnBattle);}
constexpr bool CarriesStarsIn(unsigned id){return HasQuestMapFlag(id,kMapCarriesStarsIn);}
constexpr bool AutosavesOnArrival(unsigned id){return HasQuestMapFlag(id,kMapAutosaveOnArrival);}
constexpr bool UsesGenericCast(unsigned id){return HasQuestMapFlag(id,kMapGenericCast);}
constexpr unsigned SceneTextureLayerBudget(unsigned id){const auto* map=FindQuestMap(id);return map?map->counts.scene_texture_layers:0;}
// Scene plus front-end layers may pass 256 on these rows (row 0 stands at 255); the load still checks maxImageArrayLayers.
constexpr bool UsesRetailDispatcherDelays(unsigned id){return HasQuestMapFlag(id,kMapRetailDispatcherDelays);}
constexpr bool HasPlacedStars(unsigned id){return HasQuestMapFlag(id,kMapPlacedStars);}
constexpr unsigned PlacedStarCount(unsigned id){const auto* map=FindQuestMap(id);return map?map->counts.stars:0U;}
constexpr bool HasWalkingSpellLesson(unsigned id){return HasQuestMapFlag(id,kMapSpellLesson);}
constexpr bool HasCreatureRuntime(unsigned id){return HasQuestMapFlag(id,kMapCreatures);}
constexpr bool HasDirectorCreaturesOnly(unsigned id){return HasCreatureRuntime(id)&&HasQuestMapFlag(id,kMapDirectorCreaturesOnly);}
constexpr bool HasStandaloneSnails(unsigned id){return HasQuestMapFlag(id,kMapStandaloneSnails)&&!HasQuestMapFlag(id,kMapGrounds);}
constexpr bool HasGnomes(unsigned id){return HasQuestMapFlag(id,kMapGnomes);}
constexpr bool IsRemembrallChase(unsigned id){return HasQuestMapFlag(id,kMapRemembrallChase);}
constexpr bool HasFire1Runtime(unsigned id){return HasQuestMapFlag(id,kMapFire1Runtime);}
constexpr bool HasGroundsSnails(unsigned id){return HasQuestMapFlag(id,kMapGroundsSnails);}
constexpr bool HasQuidditchMatch(unsigned id){return HasQuestMapFlag(id,kMapQuidditch);}
// Loads the Lumos gesture profile and voice keyword (castable once lesson_best[kLumosLesson]>0).
constexpr bool HasLumosSpellProfile(unsigned id){return HasQuestMapFlag(id,kMapLumosSpell);}
// alias used by the Lumos runtime.
constexpr bool HasLumosSpell(unsigned id){return HasLumosSpellProfile(id);}
constexpr bool HasDungeonRuntime(unsigned id){return HasQuestMapFlag(id,kMapDungeon);}
constexpr bool IsPreTrollMap(unsigned id){return HasQuestMapFlag(id,kMapPreTroll);}
constexpr bool HasTrollChase(unsigned id){return HasQuestMapFlag(id,kMapTrollChase);}
constexpr bool HasTrollChapter(unsigned id){return IsPreTrollMap(id)||HasTrollChase(id);}
// Quidditch match maps.
constexpr bool IsQuidditchMap(unsigned id){return HasQuestMapFlag(id,kMapQuidditch);}
constexpr bool IsSneakQuestMap(unsigned id){return HasQuestMapFlag(id,kMapSneak);}
constexpr bool HasFluffyBoss(unsigned id){return HasQuestMapFlag(id,kMapFluffyBoss);}
// Lev5_Snare room director (quest_snare_room.h).
constexpr bool HasSnareRoom(unsigned id){return HasQuestMapFlag(id,kMapSnareRoom);}
inline constexpr unsigned kSnareMapId=25;
constexpr bool HasChessBoard(unsigned id){return HasQuestMapFlag(id,kMapChessBoard);}
constexpr bool HasFinaleRuntime(unsigned id){return HasQuestMapFlag(id,kMapFinale);}
constexpr bool HasAmbientPatrol(unsigned id){return HasQuestMapFlag(id,kMapAmbientPatrol);}
constexpr bool CooksAuthoredMeshActors(unsigned id){return HasQuestMapFlag(id,kMapAuthoredMeshActors);}
// The story book a row plays as a map interlude (FEStoryBookPage book index); the
// opening book (3) is the front end's. Retail only fires book 6 (Lev5_Final CutScene17); the
// relays of Lev_Tut2, Lev2_Quid1 and Lev4_Sneak have no firer and cannot be touched.
constexpr unsigned InterludeStoryBook(unsigned id){return HasQuestMapFlag(id,kMapFinale)?6U:0U;}
constexpr bool CooksActorMeshSwaps(unsigned id){return HasQuestMapFlag(id,kMapActorMeshSwaps);}
constexpr bool HasEndingScene(unsigned id){return HasQuestMapFlag(id,kMapEndingScene);} // Snapes_Office
constexpr bool UsesBlockVolumes(unsigned id){return HasQuestMapFlag(id,kMapBlockVolumes);}
// Map 7 TriggerReportCard0 decision.
constexpr bool ReportCardIsTriggerOnly(unsigned id){return HasQuestMapFlag(id,kMapReportCardTriggerOnly);}
// see kMapBushWitherMesh.
constexpr bool CooksBushWitherMesh(unsigned id){return HasQuestMapFlag(id,kMapBushWitherMesh);}
constexpr bool HasLumosChallengeRules(unsigned id){return HasQuestMapFlag(id,kMapLumosChallenge);}
// Maps whose authored Mover/SpecialEvent sounds are loaded and played. Earlier
// maps keep their hand-tuned cues until they get their own device pass.
// Shipped maps without the flag also skip the generic mover tracker (SetupWorldAudio); where that
// tracker runs it owns the mover cues and the mover_cue path steps aside.
constexpr bool PlaysAuthoredMoverSounds(unsigned id){return HasQuestMapFlag(id,kMapAuthoredMoverSounds);}
// Maps that mix every AmbientSound/ParticleFX ambient loop by distance instead
// of one global loop.
constexpr bool PlaysAuthoredAmbientLoops(unsigned id){return HasQuestMapFlag(id,kMapAuthoredAmbientLoops);}
constexpr bool UsesAuthoredPropBlocking(unsigned id){return HasQuestMapFlag(id,kMapAuthoredPropBlocking);}
// Lev3_PreDungeon runtime (patrol loop, gnome ambush, merchant), by table row.
constexpr bool IsPreDungeonQuestMap(unsigned id){const auto* map=FindQuestMap(id);return map&&map->package_path=="Maps/Lev3_PreDungeon.unr";}
// CHALLENGE_WORLD bank version written for a walking map.
// 7 = v3 + PREDUNGEON bank; 7: the bank ends with the quoted
// dungeon::Runtime state (DG1). The two rows differ, so the shared number never mixes banks.
// 8 = v3 + TROLL_WORLD bank (Lev3_Troll chase snapshot, last live phase).
constexpr unsigned ChallengeWorldVersion(unsigned id){return HasReturnBattle(id)?5U:HasGroundsRuntime(id)?6U:
    IsPreDungeonQuestMap(id)?7U:HasDungeonRuntime(id)?7U:HasTrollChase(id)?8U:3U;}
// World banks a restore accepts: the current one, v1-v3 on v3 rows,
// and on Lev3_Troll the v3 bank written before TROLL_WORLD (no snapshot).
constexpr bool AcceptsChallengeWorldVersion(unsigned id,unsigned version){
    return version==ChallengeWorldVersion(id)||(ChallengeWorldVersion(id)==3&&version>=1&&version<=3)||(HasTrollChase(id)&&version==3);}
// A bank written by the authored-checkpoint rules (CHALLENGE_WORLD 3+
// on its row), as opposed to the older free-position banks.
constexpr bool IsCurrentChallengeWorldVersion(unsigned id,unsigned version){
    return version==ChallengeWorldVersion(id)||(HasTrollChase(id)&&version==3);}
// True for a world bank this row's authored-checkpoint rules wrote
// ("CHALLENGE_WORLD <n> " with IsCurrentChallengeWorldVersion).
constexpr bool IsCurrentChallengeBank(unsigned id,std::string_view world){
    constexpr std::string_view kMagic="CHALLENGE_WORLD ";
    if(!world.starts_with(kMagic))return false;
    unsigned version=0;std::size_t at=kMagic.size(),digits=0;
    for(;at<world.size()&&world[at]>='0'&&world[at]<='9'&&digits<4;++at,++digits)version=version*10+static_cast<unsigned>(world[at]-'0');
    return digits&&at<world.size()&&world[at]==' '&&IsCurrentChallengeWorldVersion(id,version);
}
// Placed Harry export of the map; 0 when the row asks for census resolution.
constexpr std::int32_t QuestHarryActor(unsigned id){const auto* map=FindQuestMap(id);return map?map->harry_actor:0;}
// Row census counts (zeros for an undeclared id).
constexpr QuestMapCensusCounts QuestMapCounts(unsigned id){const auto* map=FindQuestMap(id);return map?map->counts:QuestMapCensusCounts{};}

// The consolidated campaign-id names agree with the table rows. Package paths are compared
// exactly, so this is a compile-time check.
constexpr const QuestMapDescriptor* FindQuestMapByPackage(std::string_view package){
    for(const auto& map:kQuestMaps)if(map.package_path==package)return &map;
    return nullptr;
}
constexpr bool QuestMapIdIs(std::string_view package,unsigned id){const auto* map=FindQuestMapByPackage(package);return map&&map->id==id;}
static_assert(kQuestMaps.size()==kLastCampaignMapId+1,"one row per campaign id");
static_assert(QuestMapIdIs("Maps/Lev2_Inc_A.unr",kLev2IncAMapId));
static_assert(QuestMapIdIs("Maps/Lev2_Inc_B.unr",kLev2IncBMapId));
static_assert(QuestMapIdIs("Maps/Lev2_HogFront_2.unr",kLev2HogFront2MapId));
static_assert(QuestMapIdIs("Maps/Lev2_RemChase.unr",kLev2RemChaseMapId));
static_assert(QuestMapIdIs("Maps/Lev2_HogFront_3.unr",kLev2HogFront3MapId));
static_assert(QuestMapIdIs("Maps/Lev2_Fire2.unr",kLev2Fire2MapId));
static_assert(QuestMapIdIs("Maps/Lev2_fire1.unr",kLev2Fire1MapId));
static_assert(QuestMapIdIs("Maps/Lev2_Quid1.unr",kLev2Quid1MapId));
static_assert(QuestMapIdIs("Maps/Lev3_Intro.unr",kLev3IntroMapId));
static_assert(QuestMapIdIs("Maps/Lev3_Lumos.unr",kLev3LumosMapId));
static_assert(QuestMapIdIs("Maps/Lev3_PreDungeon.unr",kLev3PreDungeonMapId));
static_assert(QuestMapIdIs("Maps/Lev3_Dungeon.unr",kLev3DungeonMapId));
static_assert(QuestMapIdIs("Maps/Lev3_DungeonB.unr",kLev3DungeonBMapId));
static_assert(QuestMapIdIs("Maps/Lev3_PreTroll.unr",kLev3PreTrollMapId));
static_assert(QuestMapIdIs("Maps/Lev3_Troll.unr",kLev3TrollMapId));
static_assert(QuestMapIdIs("Maps/Lev3_Quid2.unr",kLev3Quid2MapId));
static_assert(QuestMapIdIs("Maps/Lev4_Sneak.unr",kLev4SneakMapId));
static_assert(QuestMapIdIs("Maps/Lev4_Sneak2.unr",kLev4Sneak2MapId));
static_assert(QuestMapIdIs("Maps/Lev5_fluffy.unr",kLev5FluffyMapId));
static_assert(QuestMapIdIs("Maps/Lev5_Snare.unr",kLev5SnareMapId));
static_assert(QuestMapIdIs("Maps/Lev5_FlyKeys.unr",kLev5FlyKeysMapId));
static_assert(QuestMapIdIs("Maps/Lev5_Chess.unr",kLev5ChessMapId));
static_assert(QuestMapIdIs("Maps/Lev5_Final.unr",kLev5FinalMapId));
static_assert(QuestMapIdIs("Maps/Snapes_Office.unr",kSnapesOfficeMapId));
} // namespace hpvr::quest
