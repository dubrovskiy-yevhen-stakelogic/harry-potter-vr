#include "pcvr_bench.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
FARPROC DeskExport(const char* name) {
    const HMODULE runtime = GetModuleHandleW(L"hpvr_deskxr.dll");
    return runtime ? GetProcAddress(runtime, name) : nullptr;
}
}  // namespace

namespace hpvr::pcvr {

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
}

void ReportBenchWalk(unsigned finished) {
    using Report = void (*)(int);
    static const auto report = reinterpret_cast<Report>(reinterpret_cast<void*>(DeskExport("hpvrDeskReportWalk")));
    if (report) report(static_cast<int>(finished));
}

}  // namespace hpvr::pcvr
