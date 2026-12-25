#pragma once

// The one owner of the cutscene black layer (retail
// PlayerPawn.ClientFadeIn / ClientFadeOut) for every campaign map. The
// interpreter feeds it FadeIn/FadeOut lines, the scene opens each level with
// it, and RecordDeathFade draws alpha() once on the head-locked quad.
//
//  * PlayerPawn.PreBeginPlay runs ClientFadeIn(black, 1.0): a level opens black
//    and clears over one second.
//  * CutScene.PostBeginPlay with bDelayLevelFadeIn stops that ramp: the level
//    stays black until the scene's own FadeIn line. Every retail level-load
//    scene that has a FadeIn either sets the flag or fades in on its first
//    line, so a level-start scene that contains a FadeIn holds the black here.
//  * ClientFadeIn(t) restarts from black and clears over t seconds.
//  * ClientFadeOut(t) darkens over t seconds and stays black until the next
//    FadeIn, also across chained scenes and into a level change.
//
// VR addition: a player who has control back is never left blind. When a
// script ended faded and nothing took over within kBlindGraceSeconds, the
// layer clears by itself.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

namespace hpvr::quest::cutscene_fade {

inline constexpr float kLevelOpenSeconds = 1.0F;
inline constexpr float kBlindGraceSeconds = 1.5F;
inline constexpr float kReleaseSeconds = .5F;
inline constexpr float kMaximumSeconds = 60.0F;

// Folded op names only ("fadein"/"fadeout").
[[nodiscard]] constexpr bool IsFadeOp(std::string_view op) { return op == "fadein" || op == "fadeout"; }

// UnrealScript float(): leading number, trailing text ignored; junk is 0.
[[nodiscard]] inline float ParseSeconds(std::string_view argument) {
    const std::string text(argument);
    char* end = nullptr;
    const float seconds = std::strtof(text.c_str(), &end);
    if (end == text.c_str() || !std::isfinite(seconds) || seconds <= 0) return 0;
    return std::min(seconds, kMaximumSeconds);
}

class Fade {
public:
    // Level (re)start: black now, clear one second after the world first runs.
    void OpenLevel() { alpha_ = 1; target_ = 0; rate_ = 1 / kLevelOpenSeconds; opening_ = true; blind_ = 0; }
    // A scene starts. During the level opening a scene that carries its own
    // FadeIn keeps the level black until that line (bDelayLevelFadeIn).
    void SceneStarted(bool has_fade_in) {
        blind_ = 0;
        if (!opening_ || !has_fade_in) return;
        alpha_ = target_ = 1; rate_ = 0; opening_ = false;
    }
    bool Apply(std::string_view op, std::string_view argument) {
        if (!IsFadeOp(op)) return false;
        const float seconds = ParseSeconds(argument);
        const bool out = op == "fadeout";
        opening_ = false; blind_ = 0;
        target_ = out ? 1.0F : 0.0F;
        if (seconds <= 0) { alpha_ = target_; rate_ = 0; return true; }
        // FadeOut keeps the darkness already on screen: retail's restart from
        // clear would flash the hidden set for one frame.
        if (!out) alpha_ = 1;
        rate_ = 1 / seconds;
        return true;
    }
    // The player stays on this map (release end, blocked travel, skipped scene).
    void Clear() { alpha_ = target_ = rate_ = blind_ = 0; opening_ = false; }
    void Release() {
        opening_ = false; blind_ = 0;
        if (alpha_ <= 0 && target_ <= 0) return;
        target_ = 0; rate_ = 1 / kReleaseSeconds;
    }
    // `scripted`: a cutscene, a queued one, a level change or a menu page owns
    // the view, so black is intended.
    void Advance(float seconds, bool scripted) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        if (alpha_ < target_) alpha_ = std::min(target_, alpha_ + rate_ * seconds);
        else if (alpha_ > target_) alpha_ = std::max(target_, alpha_ - rate_ * seconds);
        if (opening_ && alpha_ <= 0) opening_ = false;
        if (scripted || target_ <= 0) { blind_ = 0; return; }
        blind_ += seconds;
        if (blind_ >= kBlindGraceSeconds) Release();
    }
    [[nodiscard]] float alpha() const { return alpha_; }
    [[nodiscard]] float target() const { return target_; }
    [[nodiscard]] bool opening() const { return opening_; }

private:
    float alpha_ = 0, target_ = 0, rate_ = 0, blind_ = 0;
    bool opening_ = false;
};

} // namespace hpvr::quest::cutscene_fade
