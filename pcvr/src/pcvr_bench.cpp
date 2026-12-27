#include "pcvr_bench.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdint>

namespace {
FARPROC DeskExport(const char* name) {
    const HMODULE runtime = GetModuleHandleW(L"hpvr_deskxr.dll");
    return runtime ? GetProcAddress(runtime, name) : nullptr;
}
}  // namespace

namespace hpvr::pcvr {
#ifdef HPVR_DEVELOPER_MAPS
void AdvanceBenchAudio(std::int64_t nanoseconds);  // aaudio_wasapi.cpp
#endif

bool PollBenchCommand(std::string* line) {
    using Poll = int (*)(char*, int);
    static const auto poll = reinterpret_cast<Poll>(reinterpret_cast<void*>(DeskExport("hpvrDeskPollCommand")));
    char text[256];
    if (!poll || !line || poll(text, sizeof(text)) <= 0) return false;
    *line = text;
    return true;
}

void SetBenchLook(double yaw, double pitch, double aim_distance) {
    using Look = void (*)(double, double, double);
    static const auto look = reinterpret_cast<Look>(reinterpret_cast<void*>(DeskExport("hpvrDeskSetLook")));
    if (look) look(yaw, pitch, aim_distance);
}

void ReportBenchState(bool cutscene, bool menu) {
    using Report = void (*)(int, int);
    static const auto report = reinterpret_cast<Report>(reinterpret_cast<void*>(DeskExport("hpvrDeskReportState")));
    if (report) report(cutscene, menu);
#ifdef HPVR_DEVELOPER_MAPS
    // Lockstep: sound moves with the runtime's clock, at most by the 50 ms that the game step takes at most.
    using Clock = long long (*)();
    static const auto clock = reinterpret_cast<Clock>(reinterpret_cast<void*>(DeskExport("hpvrDeskLockstepTime")));
    static long long last = 0;
    if (const long long now = clock ? clock() : 0; now > 0) {
        if (last > 0) AdvanceBenchAudio(std::min(now - last, 50000000LL));
        last = now;
    }
#endif
}

void ReportBenchWalk(unsigned finished) {
    using Report = void (*)(int);
    static const auto report = reinterpret_cast<Report>(reinterpret_cast<void*>(DeskExport("hpvrDeskReportWalk")));
    if (report) report(static_cast<int>(finished));
}

}  // namespace hpvr::pcvr
