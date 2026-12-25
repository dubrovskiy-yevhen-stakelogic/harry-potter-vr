#pragma once
// HarryPotter.ronclass / hermioneclass / nevilleclass (Lev2_Inc_A classroom):
// auto state lookaround loops idle -> write -> look for ever.
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace hpvr::quest::classmates {

struct Script {
    float idle = 0, write = 0, look = 0;  // Sleep() behind each LoopAnim
    bool has_idle = true;                 // skronclassMesh has no 'idle': LoopAnim fails, the last pose stays
};
struct Lengths { float idle = 1, write = 1, look = 1; };
struct Pose { const char* clip = "breathe"; float time = 0; };

// Class name, folded to lower case.
inline const Script* ScriptForClass(std::string_view name) {
    static constexpr Script ron{2, 14, 1, false}, hermione{8, 5, 2}, neville{5, 10, 3};
    if (const auto dot = name.rfind('.'); dot != name.npos) name.remove_prefix(dot + 1);
    return name == "ronclass" ? &ron : name == "hermioneclass" ? &hermione : name == "nevilleclass" ? &neville : nullptr;
}
inline bool IsScriptClip(std::string_view clip) { return clip == "write" || clip == "look"; }

// Sleep, then FinishAnim: a stage ends with the loop that is running when its Sleep is over.
inline float StageSeconds(float sleep, float clip) {
    return clip > 0 ? std::max(1.0F, std::ceil(sleep / clip - .0001F)) * clip : sleep;
}
inline Pose PoseAt(const Script& script, const Lengths& length, float seconds) {
    const float idle = script.has_idle ? StageSeconds(script.idle, length.idle) : script.idle;
    const float write = StageSeconds(script.write, length.write), look = StageSeconds(script.look, length.look);
    float at = std::fmod(std::max(0.0F, seconds), idle + write + look);
    if (at < idle) {
        if (script.has_idle) return {"breathe", std::fmod(at, length.idle)};
        return {"look", length.look * .999F};
    }
    if ((at -= idle) < write) return {"write", std::fmod(at, length.write)};
    return {"look", std::fmod(at - write, length.look)};
}

}  // namespace hpvr::quest::classmates
