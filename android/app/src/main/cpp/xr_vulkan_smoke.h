#pragma once

#include <openxr/openxr.h>

#include <filesystem>
#include <memory>
#if !defined(_WIN32)
struct ANativeActivity;
#endif

namespace hpvr::quest {

class XrVulkanSmoke final {
public:
    XrVulkanSmoke();
    ~XrVulkanSmoke();

    XrVulkanSmoke(const XrVulkanSmoke&) = delete;
    XrVulkanSmoke& operator=(const XrVulkanSmoke&) = delete;

    [[nodiscard]] bool InitializeGraphics(XrInstance instance,
                                          XrSystemId system_id,bool metrics_extension=false,bool performance_extension=false);
    // start_map: PCVR smoke/QA only (pcvr_main --start-map); Android passes 0.
    // bench_slot<3: PCVR desk bench (--bench-level): start_map is entered as if from level select
    // (its campaign preset, save slot bench_slot), skipping the title menu.
    [[nodiscard]] bool LoadHogwarts(
        const std::filesystem::path& data_root,const std::filesystem::path& save_root,unsigned start_map=0,
        unsigned bench_slot=3);
    [[nodiscard]] bool PumpHogwartsLoad();
    [[nodiscard]] bool CreateSession();
    void DestroySession();
    void Destroy();

    [[nodiscard]] bool PollEvents(bool* exit_requested);
    [[nodiscard]] bool RenderFrame();
    bool ConsumeCommunityRequest();
#if defined(_WIN32)
    void UpdateVoicePlatform(const std::filesystem::path& model_directory);
#else
    void UpdateVoicePlatform(ANativeActivity* activity);
#endif
    [[nodiscard]] bool IsRunning() const;
    [[nodiscard]] bool HasSession() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace hpvr::quest
