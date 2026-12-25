#pragma once
// bronzechest / bronzecauldron SetupRandomBeans.
// A container with random beans rolls every slot when it opens. Slot 0 alone may become a
// ChocolateFrog: rand(100) < 30 - GetHealth()*30, so a healthy Harry never gets one.
#include <algorithm>
#include <cstdint>
#include <vector>

namespace hpvr::quest::random_frogs {
// Pickup that only lends its mesh, on rows that place no frog of their own. Its source is
// itself and never opens, so it is never drawn or taken.
inline constexpr std::int32_t kModel = 0x28000000;
// "This container gave a frog", added to the container reference and kept with the other
// progress events. The largest map has 7252 exports. The other banks of ProgressSave::activated_events:
// padlocks +50000 (quest_objects_scene.inl), level music 60000..79999 and spent warnings
// 80000..100000 (quest_world_audio.h). A bank inside the music memory is erased by every MusicEvent.
// 10001..49999 is free.
inline constexpr std::int32_t kChosenEvent = 10000;
inline constexpr std::int32_t kMaximumSource = 40000;
constexpr std::int32_t ChosenEvent(std::int32_t source) {
    return source > 0 && source < kMaximumSource ? kChosenEvent + source : 0;
}
// Older saves have the marker at 60000 + source. A MusicEvent and a container are different
// actors, so on a map whose container `source` rolls random beans the old marker is unambiguous.
inline constexpr std::int32_t kLegacyChosenEvent = 60000;
// Moves the old markers of these containers (sorted events) into the new bank. True when it moved one.
inline bool MigrateLegacyChosenEvents(std::vector<std::int32_t>& events, const std::vector<std::int32_t>& containers) {
    bool moved = false;
    for (const auto source : containers) {
        if (source <= 0 || source >= kMaximumSource) continue;
        const auto old_it = std::lower_bound(events.begin(), events.end(), kLegacyChosenEvent + source);
        if (old_it == events.end() || *old_it != kLegacyChosenEvent + source) continue;
        events.erase(old_it);
        const auto marker = ChosenEvent(source);
        const auto at = std::lower_bound(events.begin(), events.end(), marker);
        if (at == events.end() || *at != marker) events.insert(at, marker);
        moved = true;
    }
    return moved;
}
// Reward slots end at 7, so slot 8 of the container's id block is free and already save-valid.
constexpr std::int32_t Pickup(std::int32_t source) { return 0x20000000 + source * 16 + 8; }
constexpr bool IsPickup(std::int32_t id) { return id >= 0x20000000 && id < kModel && id % 16 == 8; }
constexpr std::int32_t FirstSlot(std::int32_t source) { return 0x20000000 + source * 16; }
// Harry's health is a percentage here.
constexpr bool RollsFrog(unsigned health, std::uint32_t roll) {
    return (roll % 100U) * 10U < 300U - std::min(health, 100U) * 3U;
}
}  // namespace hpvr::quest::random_frogs
