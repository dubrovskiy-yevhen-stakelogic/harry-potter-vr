// PCVR host policy: private save root and OpenXR runtime selection.
#include "hpvr/quest_pcvr_paths.h"

#include <cstdio>
#include <cstdlib>

namespace {
int failures = 0;
void Check(bool value, const char* label) {
    if (!value) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n", label);
    }
}
}  // namespace

int main() {
    using namespace hpvr::quest;
    namespace fs = std::filesystem;
#if defined(_WIN32)
    const fs::path data = L"C:\\Users\\p\\AppData\\Local\\HPVR\\PCVR\\HP";
    const fs::path save = L"C:\\Users\\p\\AppData\\Local\\HPVR\\PCVR\\files\\SaveGames";
    Check(IsPcvrPrivateSaveRoot(data, save), "sibling private save accepted");
    Check(IsPcvrPrivateSaveRoot(fs::path(L"C:\\HP\\"), L"C:\\HPX\\SaveGames"), "prefix-named sibling accepted");
    Check(!IsPcvrPrivateSaveRoot(data, data / "SaveGames"), "save inside data rejected");
    Check(!IsPcvrPrivateSaveRoot(fs::path(L"C:\\HP\\"), L"C:\\HP\\files\\SaveGames"), "trailing separator data still rejects nesting");
    Check(!IsPcvrPrivateSaveRoot(L"c:\\users\\p\\hp", L"C:\\Users\\P\\HP\\x\\SaveGames"), "case-folded nesting rejected");
    Check(!IsPcvrPrivateSaveRoot(data, L"C:\\Users\\p\\AppData\\Local\\HPVR\\PCVR\\HP\\..\\HP\\SaveGames"), "dot-dot nesting rejected");
    Check(!IsPcvrPrivateSaveRoot(data, L"files\\SaveGames"), "relative save rejected");
    Check(!IsPcvrPrivateSaveRoot(data, L"C:\\Users\\p\\saves"), "save folder must be SaveGames");
    Check(!IsPcvrPrivateSaveRoot(fs::path{}, save), "empty data root rejected");
    Check(IsPcvrPrivateSaveRoot(L"D:\\HP", L"C:\\HPVR\\files\\SaveGames"), "other drive accepted");

    Check(PcvrRuntimeManifestFromProcess(PcvrRuntimePolicy::SteamVr,
                                         L"C:\\Steam\\steamapps\\common\\SteamVR\\bin\\win64") ==
              fs::path(L"C:\\Steam\\steamapps\\common\\SteamVR\\steamxr_win64.json"),
          "steamvr manifest from vrserver folder");
    Check(PcvrRuntimeManifestFromProcess(PcvrRuntimePolicy::Meta, L"C:\\Meta\\Support\\oculus-runtime") ==
              fs::path(L"C:\\Meta\\Support\\oculus-runtime\\oculus_openxr_64.json"),
          "meta manifest beside OVRServer");
    Check(PcvrRuntimeManifestFromProcess(PcvrRuntimePolicy::Vdxr, L"C:\\VD") ==
              fs::path(L"C:\\VD\\OpenXR\\virtualdesktop-openxr.json"),
          "vdxr manifest under OpenXR");
    const auto meta = PcvrRuntimeFallbackManifests(PcvrRuntimePolicy::Meta, L"C:\\Program Files");
    Check(meta.size() == 2 && meta[0] == fs::path(L"C:\\Program Files\\Meta Horizon\\Support\\oculus-runtime\\oculus_openxr_64.json"),
          "meta fallback prefers Meta Horizon");
    Check(PcvrRuntimeFallbackManifests(PcvrRuntimePolicy::Vdxr, L"C:\\Program Files").size() == 1, "vdxr fallback");
    Check(PcvrRuntimeFallbackManifests(PcvrRuntimePolicy::SteamVr, L"C:\\Program Files").empty(), "steamvr has no fallback");
    Check(PcvrRuntimeFallbackManifests(PcvrRuntimePolicy::Meta, fs::path{}).empty(), "no ProgramFiles, no fallback");
#endif
    Check(ParsePcvrRuntimePolicy(L"") == PcvrRuntimePolicy::System, "empty policy is system");
    Check(ParsePcvrRuntimePolicy(L"system") == PcvrRuntimePolicy::System, "system policy");
    Check(ParsePcvrRuntimePolicy(L"auto") == PcvrRuntimePolicy::Auto, "auto policy");
    Check(ParsePcvrRuntimePolicy(L"steamvr") == PcvrRuntimePolicy::SteamVr, "steamvr policy");
    Check(ParsePcvrRuntimePolicy(L"meta") == PcvrRuntimePolicy::Meta, "meta policy");
    Check(ParsePcvrRuntimePolicy(L"vdxr") == PcvrRuntimePolicy::Vdxr, "vdxr policy");
    Check(ParsePcvrRuntimePolicy(L"SteamVR") == PcvrRuntimePolicy::Invalid, "policies are lower case");
    Check(ParsePcvrRuntimePolicy(L"oculus") == PcvrRuntimePolicy::Invalid, "unknown policy rejected");
    Check(PcvrRuntimeProcessName(PcvrRuntimePolicy::Auto) == std::wstring_view(L"vrserver.exe"), "auto looks for SteamVR");
    Check(PcvrRuntimeProcessName(PcvrRuntimePolicy::System) == nullptr, "system scans nothing");
    Check(PcvrRuntimePolicyRequiresManifest(PcvrRuntimePolicy::Meta), "meta must be found");
    Check(!PcvrRuntimePolicyRequiresManifest(PcvrRuntimePolicy::Auto), "auto falls back to the system runtime");
    Check(std::string_view(PcvrRuntimePolicyName(PcvrRuntimePolicy::Vdxr)) == "vdxr", "policy name");
    if (failures != 0) return EXIT_FAILURE;
    std::puts("PCVR_PATHS_TESTS=PASS");
    return EXIT_SUCCESS;
}
