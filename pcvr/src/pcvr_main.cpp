// Harry Potter VR - PCVR host.
//
// Replaces android_main.cpp on Windows: OpenXR (XR_KHR_vulkan_enable2) on the
// desktop runtime, the same XrVulkanSmoke backend and QuestScene as the Quest
// build. Owned game data and private saves live under %LOCALAPPDATA%\HPVR\PCVR.

#include <android/log.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <vulkan/vulkan.h>

#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "hpvr/hp1_gesture_c.h"
#include "hpvr/quest_welcome.h"
#include "hpvr/quest_lifecycle.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_pcvr_paths.h"
#include "hpvr/wand_trajectory_c.h"
#include "pcvr_log.h"
#include "xr_vulkan_smoke.h"

#ifndef HPVR_PCVR_VERSION
#define HPVR_PCVR_VERSION "dev"
#endif

namespace hpvr::quest {
double PcvrThreadCpuMs() {
    FILETIME creation{}, exit{}, kernel{}, user{};
    if (!GetThreadTimes(GetCurrentThread(), &creation, &exit, &kernel, &user)) return 0;
    const auto ticks = [](const FILETIME& t) {
        return (static_cast<std::uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
    };
    return static_cast<double>(ticks(kernel) + ticks(user)) * 1e-4;  // 100 ns units
}
}  // namespace hpvr::quest

namespace {

constexpr char kLogTag[] = "HPVR.PCVR";
#define HPVR_LOGI(...) __android_log_print(ANDROID_LOG_INFO, kLogTag, __VA_ARGS__)
#define HPVR_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, kLogTag, __VA_ARGS__)

std::atomic<bool> g_quit{false};

BOOL WINAPI OnConsoleControl(DWORD) {
    g_quit.store(true);
    Sleep(2000);  // Give the main loop time to end the XR session cleanly.
    return TRUE;
}

struct PcvrHost {
    hpvr::quest::HostLifecycle lifecycle{};
    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId system_id = XR_NULL_SYSTEM_ID;
    bool metrics_extension = false;
    bool performance_extension = false;
    hpvr::quest::XrVulkanSmoke stereo_smoke{};
    std::filesystem::path data_root;
    std::filesystem::path files_root;
    std::filesystem::path voice_model;
    unsigned start_map = 0;  // --start-map <id>: smoke/QA only (shipped, or developer preview with the switch).
    unsigned bench_slot = 3; // --bench-level <id>: desk bench, enter start_map like level select (slot 3 = GAME 3).
};

std::wstring EnvironmentValue(const wchar_t* name) {
    const DWORD length = GetEnvironmentVariableW(name, nullptr, 0);
    if (length == 0) return {};
    std::wstring value(length, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, value.data(), length);
    value.resize(written);
    return value;
}

std::filesystem::path ExecutableDirectory() {
    std::wstring buffer(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(length);
    return std::filesystem::path(buffer).parent_path();
}

std::string Utf8(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

// Selects the OpenXR runtime for this process only (never the registry).
// HPVR_XR_RUNTIME = auto | system | steamvr | meta | vdxr. Explicit
// XR_RUNTIME_JSON always wins. "auto" picks a running SteamVR, otherwise the
// system default runtime.
bool SelectRuntime() {
    using hpvr::quest::PcvrRuntimePolicy;
    if (!EnvironmentValue(L"XR_RUNTIME_JSON").empty()) return true;
    const PcvrRuntimePolicy policy = hpvr::quest::ParsePcvrRuntimePolicy(EnvironmentValue(L"HPVR_XR_RUNTIME"));
    if (policy == PcvrRuntimePolicy::System) return true;
    if (policy == PcvrRuntimePolicy::Invalid) {
        HPVR_LOGE("[hpvr.pcvr.runtime] status=INVALID_POLICY expected=auto|system|steamvr|meta|vdxr");
        return false;
    }
    std::filesystem::path manifest;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    const wchar_t* wanted = hpvr::quest::PcvrRuntimeProcessName(policy);
    for (BOOL found = snapshot != INVALID_HANDLE_VALUE && Process32FirstW(snapshot, &entry); found;
         found = Process32NextW(snapshot, &entry)) {
        if (_wcsicmp(entry.szExeFile, wanted) != 0) continue;
        const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (process == nullptr) continue;
        std::wstring image(32768, L'\0');
        DWORD size = static_cast<DWORD>(image.size());
        if (QueryFullProcessImageNameW(process, 0, image.data(), &size)) {
            image.resize(size);
            const auto candidate =
                hpvr::quest::PcvrRuntimeManifestFromProcess(policy, std::filesystem::path(image).parent_path());
            std::error_code error;
            if (std::filesystem::is_regular_file(candidate, error)) manifest = candidate;
        }
        CloseHandle(process);
        if (!manifest.empty()) break;
    }
    if (snapshot != INVALID_HANDLE_VALUE) CloseHandle(snapshot);
    if (manifest.empty()) {
        for (const auto& candidate :
             hpvr::quest::PcvrRuntimeFallbackManifests(policy, EnvironmentValue(L"ProgramFiles"))) {
            std::error_code error;
            if (std::filesystem::is_regular_file(candidate, error)) {
                manifest = candidate;
                break;
            }
        }
    }
    if (!manifest.empty()) {
        SetEnvironmentVariableW(L"XR_RUNTIME_JSON", manifest.c_str());
        HPVR_LOGI("[hpvr.pcvr.runtime] status=SELECTED policy=%s manifest=%s system_default=UNCHANGED",
                  policy == PcvrRuntimePolicy::Auto ? "steamvr" : hpvr::quest::PcvrRuntimePolicyName(policy),
                  Utf8(manifest).c_str());
        return true;
    }
    if (policy == PcvrRuntimePolicy::Meta) {
        HPVR_LOGE("[hpvr.pcvr.runtime] status=NOT_FOUND hint=\"Install/open the Meta Horizon Link app and connect the headset\"");
        return false;
    }
    if (policy == PcvrRuntimePolicy::Vdxr) {
        HPVR_LOGE("[hpvr.pcvr.runtime] status=NOT_FOUND hint=\"Open Virtual Desktop Streamer and connect the headset\"");
        return false;
    }
    if (policy == PcvrRuntimePolicy::SteamVr) {
        HPVR_LOGE("[hpvr.pcvr.runtime] status=NOT_FOUND hint=\"Start SteamVR and connect the headset first\"");
        return false;
    }
    HPVR_LOGI("[hpvr.pcvr.runtime] status=SYSTEM_DEFAULT");
    return true;
}

bool ValidatePortableCore() {
    const std::uint32_t wand_abi = hpvr_wand_abi_version();
    const std::uint32_t gesture_abi = hpvr_hp1_gesture_abi_version();
    const bool valid = wand_abi == HPVR_WAND_ABI_VERSION && gesture_abi == HPVR_HP1_GESTURE_ABI_VERSION;
    HPVR_LOGI("[hpvr.quest.portable_core] wand_abi=%u gesture_abi=%u status=%s", wand_abi, gesture_abi,
              valid ? "READY" : "ABI_MISMATCH");
    return valid;
}

bool PrepareOwnedScene(PcvrHost& host) {
    constexpr std::array<std::string_view, 3> required_files{
        "system/HPBase.u",
        "system/HarryPotter.u",
        "Maps/Lev_Tut1.unr",
    };
    std::uint32_t present = 0;
    for (const std::string_view relative : required_files) {
        std::error_code error;
        if (std::filesystem::is_regular_file(host.data_root / relative, error) && !error) ++present;
    }
    HPVR_LOGI("[hpvr.quest.data] root=%s required_present=%u required_total=%zu status=%s",
              Utf8(host.data_root).c_str(), present, required_files.size(),
              present == required_files.size() ? "READY" : "IMPORT_REQUIRED");
    if (present != required_files.size()) return false;

    constexpr float kAcceptedMetersPerUnrealUnit = 0.02F;
    const std::string map_utf8 = Utf8(host.data_root / "Maps/Lev_Tut1.unr");
    hpvr_hp1_player_start_report report{};
    const std::uint32_t status =
        hpvr_hp1_load_player_start_utf8(map_utf8.c_str(), kAcceptedMetersPerUnrealUnit, 0, &report);
    if (status != HPVR_HP1_PROFILE_OK || report.status != HPVR_HP1_PROFILE_OK ||
        report.abi_version != HPVR_HP1_PLAYER_START_ABI_VERSION || report.available_player_start_count == 0 ||
        report.location_serialized == 0) {
        HPVR_LOGE("[hpvr.quest.data.probe] status=REJECTED result=%u report=%u abi=%u starts=%u error=%s", status,
                  report.status, report.abi_version, report.available_player_start_count, report.error);
        return false;
    }
    std::error_code error;
    const auto save_root = host.files_root / "SaveGames";
    std::filesystem::create_directories(save_root, error);
    if (!host.stereo_smoke.LoadHogwarts(host.data_root, save_root, host.start_map, host.bench_slot)) {
        HPVR_LOGE("[hpvr.quest.data.probe] scene=REJECTED");
        return false;
    }
    HPVR_LOGI("[hpvr.quest.data.probe] scene=QUEUED startup=NON_BLOCKING");
    return true;
}

bool XrSucceeded(const XrResult result, const char* operation) {
    if (XR_SUCCEEDED(result)) return true;
    HPVR_LOGE("[hpvr.quest.xr.error] operation=%s result=%d", operation, static_cast<int>(result));
    return false;
}

bool HasExtension(const std::vector<XrExtensionProperties>& extensions, const std::string_view requested) {
    return std::any_of(extensions.begin(), extensions.end(),
                       [requested](const XrExtensionProperties& e) { return requested == e.extensionName; });
}

void DestroyOpenXr(PcvrHost& host) {
    host.stereo_smoke.Destroy();
    host.system_id = XR_NULL_SYSTEM_ID;
    if (host.instance != XR_NULL_HANDLE) {
        const XrResult result = xrDestroyInstance(host.instance);
        HPVR_LOGI("[hpvr.quest.openxr] destroy_instance_result=%d", static_cast<int>(result));
        host.instance = XR_NULL_HANDLE;
    }
}

bool InitializeOpenXr(PcvrHost& host) {
    if (host.instance != XR_NULL_HANDLE) return true;
    std::uint32_t extension_count = 0;
    if (!XrSucceeded(xrEnumerateInstanceExtensionProperties(nullptr, 0, &extension_count, nullptr),
                     "xrEnumerateInstanceExtensionProperties(count)"))
        return false;
    std::vector<XrExtensionProperties> extensions(extension_count, {XR_TYPE_EXTENSION_PROPERTIES});
    if (!XrSucceeded(xrEnumerateInstanceExtensionProperties(nullptr, extension_count, &extension_count,
                                                            extensions.data()),
                     "xrEnumerateInstanceExtensionProperties(values)"))
        return false;
    if (!HasExtension(extensions, XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME)) {
        HPVR_LOGE("[hpvr.quest.openxr] missing_extension=%s hint=\"the active OpenXR runtime has no Vulkan support\"",
                  XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME);
        return false;
    }
    std::vector<const char*> enabled{XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME};
    if (HasExtension(extensions, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME))
        enabled.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    host.metrics_extension = HasExtension(extensions, XR_META_PERFORMANCE_METRICS_EXTENSION_NAME);
    host.performance_extension = HasExtension(extensions, XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
    if (host.performance_extension) enabled.push_back(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
    if (host.metrics_extension) enabled.push_back(XR_META_PERFORMANCE_METRICS_EXTENSION_NAME);

    XrInstanceCreateInfo create_info{XR_TYPE_INSTANCE_CREATE_INFO};
    std::strncpy(create_info.applicationInfo.applicationName, "Harry Potter VR", XR_MAX_APPLICATION_NAME_SIZE - 1);
    std::strncpy(create_info.applicationInfo.engineName, "HPVR clean-room", XR_MAX_ENGINE_NAME_SIZE - 1);
    create_info.applicationInfo.applicationVersion = 1;
    create_info.applicationInfo.engineVersion = 1;
    create_info.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    create_info.enabledExtensionCount = static_cast<std::uint32_t>(enabled.size());
    create_info.enabledExtensionNames = enabled.data();
    if (!XrSucceeded(xrCreateInstance(&create_info, &host.instance), "xrCreateInstance")) {
        host.instance = XR_NULL_HANDLE;
        return false;
    }
    XrInstanceProperties properties{XR_TYPE_INSTANCE_PROPERTIES};
    if (XR_SUCCEEDED(xrGetInstanceProperties(host.instance, &properties)))
        HPVR_LOGI("[hpvr.pcvr.runtime] name=\"%s\" version=%u.%u.%u", properties.runtimeName,
                  XR_VERSION_MAJOR(properties.runtimeVersion), XR_VERSION_MINOR(properties.runtimeVersion),
                  XR_VERSION_PATCH(properties.runtimeVersion));

    XrSystemGetInfo system_info{XR_TYPE_SYSTEM_GET_INFO};
    system_info.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if (!XrSucceeded(xrGetSystem(host.instance, &system_info, &host.system_id), "xrGetSystem")) {
        HPVR_LOGE("[hpvr.quest.openxr] status=NO_HEADSET hint=\"connect and wake the headset, then start again\"");
        DestroyOpenXr(host);
        return false;
    }
    std::uint32_t view_count = 0;
    if (!XrSucceeded(xrEnumerateViewConfigurationViews(host.instance, host.system_id,
                                                       XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &view_count,
                                                       nullptr),
                     "xrEnumerateViewConfigurationViews(count)") ||
        view_count != 2) {
        HPVR_LOGE("[hpvr.quest.openxr] status=INVALID_STEREO_VIEW_COUNT count=%u", view_count);
        DestroyOpenXr(host);
        return false;
    }
    HPVR_LOGI("[hpvr.quest.openxr] status=INSTANCE_READY system=%llu views=%u vulkan_enable2=1",
              static_cast<unsigned long long>(host.system_id), view_count);
    return true;
}

void ApplyEvent(PcvrHost& host, const hpvr::quest::HostEvent event) {
    const auto transition = host.lifecycle.Apply(event);
    if (transition.should_start_session) {
        if (InitializeOpenXr(host) &&
            host.stereo_smoke.InitializeGraphics(host.instance, host.system_id, host.metrics_extension,
                                                 host.performance_extension) &&
            host.stereo_smoke.CreateSession()) {
            HPVR_LOGI("[hpvr.quest.lifecycle] session=CREATED");
        } else {
            HPVR_LOGE("[hpvr.quest.lifecycle] session=FAILED");
        }
    }
    if (transition.should_stop_session) host.stereo_smoke.DestroySession();
    if (transition.should_destroy_runtime) DestroyOpenXr(host);
}

bool HasArgument(int argc, wchar_t** argv, const wchar_t* name) {
    for (int index = 1; index < argc; ++index)
        if (_wcsicmp(argv[index], name) == 0) return true;
    return false;
}

std::filesystem::path ArgumentPath(int argc, wchar_t** argv, const wchar_t* name) {
    for (int index = 1; index + 1 < argc; ++index)
        if (_wcsicmp(argv[index], name) == 0) return argv[index + 1];
    return {};
}

void Fail(const char* message) {
    std::fprintf(stderr, "\n%s\n", message);
    HPVR_LOGE("[hpvr.pcvr.host] status=FAILED message=\"%s\"", message);
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCtrlHandler(OnConsoleControl, TRUE);
    PcvrHost host{};
    const std::filesystem::path local_app_data = EnvironmentValue(L"LOCALAPPDATA");
    const std::filesystem::path private_root = local_app_data.empty() ? ExecutableDirectory() / "user"
                                                                      : local_app_data / "HPVR" / "PCVR";
    host.data_root = ArgumentPath(argc, argv, L"--data");
    if (host.data_root.empty()) host.data_root = EnvironmentValue(L"HPVR_DATA");
    if (host.data_root.empty()) host.data_root = private_root / "HP";
    host.files_root = private_root / "files";
    host.voice_model = ExecutableDirectory() / "voice";
    std::error_code error;
    std::filesystem::create_directories(host.files_root, error);
    hpvr::pcvr::OpenLog(host.files_root / "hpvr-pcvr.log", true);

    HPVR_LOGI("[hpvr.pcvr.host] status=ENTER version=%s data=%s files=%s", HPVR_PCVR_VERSION,
              Utf8(host.data_root).c_str(), Utf8(host.files_root).c_str());
    if (!ValidatePortableCore()) {
        Fail("Portable core ABI mismatch. Re-extract the release.");
        return 2;
    }
#if defined(HPVR_DEVELOPER_MAPS) && HPVR_DEVELOPER_MAPS
    // Developer builds only (-DHPVR_DEVELOPER_MAPS=ON): --developer-maps or
    // HPVR_DEVELOPER_MAPS=1 is the PCVR twin of debug.hpvr.developer_maps.
    if (HasArgument(argc, argv, L"--developer-maps") || EnvironmentValue(L"HPVR_DEVELOPER_MAPS") == L"1") {
        hpvr::quest::SetDeveloperQuestMaps(true);
        HPVR_LOGI("[hpvr.pcvr.host] developer_maps=ON");
    }
#else
    (void)&HasArgument;
#endif
#if defined(HPVR_DEVELOPER_MAPS) && HPVR_DEVELOPER_MAPS
    // Desk bench: --bench-level <id> starts that map in save slot 3 with the level-select campaign preset,
    // no title menu. Developer builds only.
    if (const auto bench = ArgumentPath(argc, argv, L"--bench-level").wstring(); !bench.empty()) {
        wchar_t* end = nullptr;
        const unsigned long id = std::wcstoul(bench.c_str(), &end, 10);
        if (end == bench.c_str() || *end != L'\0' || id > 0xFFFFUL || !hpvr::quest::IsReachableQuestMap(static_cast<unsigned>(id))) {
            Fail("--bench-level expects a reachable map id (use --developer-maps for preview maps).");
            hpvr::pcvr::CloseLog();
            return 3;
        }
        host.start_map = static_cast<unsigned>(id);
        host.bench_slot = 2;
        HPVR_LOGI("[hpvr.pcvr.host] bench_level=%u", host.start_map);
    }
#endif
    if (const auto start = ArgumentPath(argc, argv, L"--start-map").wstring(); !start.empty()) {
        // Test option (--start-map): loads a shipped map instead of map 0.
        // A developer-preview map is accepted only while developer maps are on
        // (-DHPVR_DEVELOPER_MAPS=ON build plus --developer-maps / HPVR_DEVELOPER_MAPS=1).
        wchar_t* end = nullptr;
        const unsigned long id = std::wcstoul(start.c_str(), &end, 10);
        if (end == start.c_str() || *end != L'\0' || id > 0xFFFFUL ||
            !hpvr::quest::IsReachableQuestMap(static_cast<unsigned>(id))) {
            Fail("--start-map expects the id of a shipped map (or a developer-preview map with --developer-maps).");
            hpvr::pcvr::CloseLog();
            return 3;
        }
        host.start_map = static_cast<unsigned>(id);
        HPVR_LOGI("[hpvr.pcvr.host] start_map=%u", host.start_map);
    }
    if (!PrepareOwnedScene(host)) {
        Fail("Game data is missing or incomplete. Run INSTALL-PCVR.bat and select your US PC game folder.");
        hpvr::pcvr::CloseLog();
        return 3;
    }
    if (!SelectRuntime()) {
        Fail("The requested OpenXR runtime was not found. See the log above.");
        hpvr::pcvr::CloseLog();
        return 4;
    }

    using hpvr::quest::HostEvent;
    for (const HostEvent event : {HostEvent::Start, HostEvent::Resume, HostEvent::WindowReady, HostEvent::FocusGained})
        ApplyEvent(host, event);
    // A sleeping or not yet connected headset is common on PC: keep retrying
    // until it appears or the player closes the window.
    for (unsigned attempt = 1; !host.stereo_smoke.HasSession() && !g_quit.load(); ++attempt) {
        if (attempt == 1)
            std::fprintf(stderr, "\nWaiting for the headset... Start SteamVR / Meta Horizon Link / Virtual Desktop "
                                 "and put the headset on. Close this window to cancel.\n\n");
        DestroyOpenXr(host);
        for (int slice = 0; slice < 30 && !g_quit.load(); ++slice) Sleep(100);
        if (g_quit.load()) break;
        if (InitializeOpenXr(host) &&
            host.stereo_smoke.InitializeGraphics(host.instance, host.system_id, host.metrics_extension,
                                                 host.performance_extension) &&
            host.stereo_smoke.CreateSession())
            HPVR_LOGI("[hpvr.quest.lifecycle] session=CREATED attempt=%u", attempt + 1);
    }
    if (!host.stereo_smoke.HasSession()) {
        DestroyOpenXr(host);
        hpvr::pcvr::CloseLog();
        return 5;
    }

    int exit_code = 0;
    while (!g_quit.load()) {
        if (!host.stereo_smoke.PumpHogwartsLoad()) {
            HPVR_LOGE("[hpvr.quest.host] status=SCENE_ASYNC_FAILURE");
            exit_code = 6;
            break;
        }
        bool xr_exit_requested = false;
        if (!host.stereo_smoke.PollEvents(&xr_exit_requested)) {
            HPVR_LOGE("[hpvr.quest.host] status=XR_EVENT_FAILURE");
            exit_code = 7;
            break;
        }
        if (xr_exit_requested) {
            HPVR_LOGI("[hpvr.quest.host] status=XR_EXIT_REQUESTED");
            break;
        }
        if (host.stereo_smoke.IsRunning()) {
            if (!host.stereo_smoke.RenderFrame()) {
                HPVR_LOGE("[hpvr.quest.host] status=FRAME_FAILURE");
                exit_code = 8;
                break;
            }
        } else {
            Sleep(20);
        }
        host.stereo_smoke.UpdateVoicePlatform(host.voice_model);
        if (host.stereo_smoke.ConsumeCommunityRequest()) {
            // Explicit OPEN DISCORD button only.
            ShellExecuteA(nullptr, "open", hpvr::quest::kCommunityUrl, nullptr, nullptr, SW_SHOWNORMAL);
            HPVR_LOGI("[hpvr.quest.community] status=REQUESTED source=EXPLICIT_BUTTON");
        }
    }

    for (const HostEvent event : {HostEvent::FocusLost, HostEvent::Pause, HostEvent::Stop, HostEvent::Destroy})
        ApplyEvent(host, event);
    DestroyOpenXr(host);
    HPVR_LOGI("[hpvr.quest.host] status=EXIT code=%d", exit_code);
    hpvr::pcvr::CloseLog();
    return exit_code;
}
