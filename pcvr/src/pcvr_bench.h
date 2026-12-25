#pragma once
// Desk bench command channel. Developer builds only (HPVR_DEVELOPER_MAPS): the scripted-input lines
// `teleport`, `aim` and `cast` are queued by the desk OpenXR runtime (rt_desk.cpp) and polled here, in the
// same process. On any other OpenXR runtime every call is a no-op.
#include <string>

namespace hpvr::pcvr {
// Next queued command line ("teleport 1 2 3 90"), in script order.
bool PollBenchCommand(std::string* line);
// Head angles for the next frame, degrees as in the script's `look`; the wand converges at aim_distance metres.
void SetBenchLook(double yaw, double pitch, double aim_distance);
// Called every frame of a live scene: the script's `waitfree` stops its clock while either is true.
void ReportBenchState(bool cutscene, bool menu);
// Count of `walkto` / `route` lines the game has finished (arrived, stuck, timed out or rejected): the
// script clock stands at a walk line until the game has finished it. No-op on an older runtime.
void ReportBenchWalk(unsigned finished);
}  // namespace hpvr::pcvr
