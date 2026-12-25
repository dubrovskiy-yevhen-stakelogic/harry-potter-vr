#pragma once
// Level select pages and the between-level summary panel on QuestFrontEnd. Both screens draw a
// static, bakeable page (DrawKey + Quads(false)) plus small runtime overlays (lock tags, chapter
// progress, summary digits and bars) that are baked once and picked by key each frame.
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_level_select.h"

#include <string>
#include <utility>
#include <vector>

namespace hpvr::quest::levels {

// Folds the three save slots into front.level_ui.unlocks.
void RefreshLevelUnlocks(QuestFrontEnd& front);
// Main menu LEVEL SELECT: refresh unlocks, open the first page.
void OpenLevelSelect(QuestFrontEnd& front);
// LevelSlots BACK: the page and row of front.selected_map.
void ReturnToLevelSelect(QuestFrontEnd& front);
// The current page (clamped) and its row count including BACK.
unsigned CurrentLevelPage(const QuestFrontEnd& front);
unsigned LevelSelectRowCount(const QuestFrontEnd& front);
// Map of a row on the current page; nullopt for BACK.
std::optional<unsigned> LevelSelectRowMap(const QuestFrontEnd& front,unsigned row);

// Levels and LevelSummary input. page_step is -1/+1 on a fresh horizontal push.
FrontAction LevelScreensInput(QuestFrontEnd& front,int step,bool press,bool cancel,int page_step);

// Captures the travel inventory on the first gameplay frame of a map run.
// Title-menu screens invalidate it, so every new, continued or selected run
// captures again; `fresh` is set when nothing was collected yet.
void ObserveLevelEntry(QuestFrontEnd& front);
LevelSummary MakeLevelSummary(const QuestFrontEnd& front,unsigned to_map);

// Drawing. include_dynamic appends the runtime overlays (host renders and
// tests); the Quest scene draws Quads(false) and then LevelOverlayKeys.
std::vector<FrontQuad> LevelScreensQuads(const QuestFrontEnd& front,bool include_dynamic);
std::string LevelScreensDrawKey(const QuestFrontEnd& front);
std::vector<std::string> LevelOverlayKeys(const QuestFrontEnd& front);
// Every page and overlay the two screens can show, for the menu cache.
// `layout` is scratch state (screen, page, selection, summary are changed).
std::vector<std::pair<std::string,std::vector<FrontQuad>>> LevelScreenBakes(QuestFrontEnd& layout);

} // namespace hpvr::quest::levels
