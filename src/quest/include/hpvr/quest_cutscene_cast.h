#pragma once

// baseChar cutscene authoring shared by every campaign row:
// GroundSpeed class defaults for the cast the maps do not override, and the
// Turnto time. Values are read from the owned System packages; the owned test
// (quest_cutscene_presentation_tests) compares each row with the retail class
// chain, so this table is never a guess.

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

namespace hpvr::quest::cutscene_cast {

struct GroundSpeedDefault { std::string_view cls; float speed; };  // folded class name, UU/s; other cast classes keep baseChar's 50
inline constexpr float kBaseCharGroundSpeed = 50.0F;
inline constexpr std::array kGroundSpeedDefaults{
    GroundSpeedDefault{"bathroomhermione", 150}, GroundSpeedDefault{"bathroomron", 230}, GroundSpeedDefault{"bathroomtroll", 175}, GroundSpeedDefault{"bishopblack", 100},
    GroundSpeedDefault{"bishopwhite", 100}, GroundSpeedDefault{"bloodybaron", 160}, GroundSpeedDefault{"bossquirrel", 150}, GroundSpeedDefault{"bossquirrelflip", 90},
    GroundSpeedDefault{"bossrailmove", 175}, GroundSpeedDefault{"bosstrollchase", 150}, GroundSpeedDefault{"boulder", 200}, GroundSpeedDefault{"cuthagridclippers", 150},
    GroundSpeedDefault{"cuthagridnorbert", 150}, GroundSpeedDefault{"cutharry", 150}, GroundSpeedDefault{"cutnevillerememberall", 150}, GroundSpeedDefault{"cutnorbert", 150},
    GroundSpeedDefault{"cutnorbertegghatched", 150}, GroundSpeedDefault{"cutnorberteggshake", 150}, GroundSpeedDefault{"cutpercy", 150}, GroundSpeedDefault{"cutpotionharry", 150},
    GroundSpeedDefault{"cutslytherin", 150}, GroundSpeedDefault{"cutsnape", 150}, GroundSpeedDefault{"devilssnareencounter", 175}, GroundSpeedDefault{"doxie1", 200},
    GroundSpeedDefault{"dummypotionbottle", 600}, GroundSpeedDefault{"firecrab", 60}, GroundSpeedDefault{"flipbarrel", 200}, GroundSpeedDefault{"fred", 150},
    GroundSpeedDefault{"gen_fem_0", 200}, GroundSpeedDefault{"gen_fem_1", 200}, GroundSpeedDefault{"gen_fem_2", 200}, GroundSpeedDefault{"gen_fem_3", 200},
    GroundSpeedDefault{"gen_fem_4", 200}, GroundSpeedDefault{"gen_fem_5", 200}, GroundSpeedDefault{"gen_fem_6", 200}, GroundSpeedDefault{"gen_male_0", 150},
    GroundSpeedDefault{"gen_male_1", 150}, GroundSpeedDefault{"gen_male_2", 150}, GroundSpeedDefault{"gen_male_3", 150}, GroundSpeedDefault{"gen_male_4", 150},
    GroundSpeedDefault{"gen_male_5", 150}, GroundSpeedDefault{"gen_male_6", 150}, GroundSpeedDefault{"george", 100}, GroundSpeedDefault{"ghost", 150},
    GroundSpeedDefault{"h2crabbe", 150}, GroundSpeedDefault{"h2goyle", 150}, GroundSpeedDefault{"h2hagrid", 150}, GroundSpeedDefault{"h2neville", 150},
    GroundSpeedDefault{"h2sprout", 150}, GroundSpeedDefault{"harryl502", 200}, GroundSpeedDefault{"hedwig", 70}, GroundSpeedDefault{"hermione", 150},
    GroundSpeedDefault{"kingblack", 100}, GroundSpeedDefault{"kingwhite", 100}, GroundSpeedDefault{"magicpotionbottle", 600}, GroundSpeedDefault{"pawnblack", 100},
    GroundSpeedDefault{"pawnwhite", 100}, GroundSpeedDefault{"rolllog", 200}, GroundSpeedDefault{"ron", 230}, GroundSpeedDefault{"rookblack", 100},
    GroundSpeedDefault{"rookwhite", 100}, GroundSpeedDefault{"snail", 110}, GroundSpeedDefault{"sneaknorris", 60}, GroundSpeedDefault{"tut1fred", 150},
    GroundSpeedDefault{"tut1george", 150}, GroundSpeedDefault{"tut1gnome", 150}, GroundSpeedDefault{"tut1gnomegeneric", 200}, GroundSpeedDefault{"tut1hermione", 150},
    GroundSpeedDefault{"tut1mcgonagall", 150}, GroundSpeedDefault{"tut1quirrell", 150}, GroundSpeedDefault{"tut1ron", 230}, GroundSpeedDefault{"tut3flitwick", 150},
    GroundSpeedDefault{"tut3hermione", 150}, GroundSpeedDefault{"tut3malfoy", 150}, GroundSpeedDefault{"venomoustent1", 770}, GroundSpeedDefault{"venomoustent2", 770},
};
// `qualified` is a folded Package.Class (or a bare class name).
[[nodiscard]] constexpr float GroundSpeedFor(std::string_view qualified) {
    const auto dot = qualified.rfind('.');
    const auto cls = dot == std::string_view::npos ? qualified : qualified.substr(dot + 1);
    for (const auto& row : kGroundSpeedDefaults) if (row.cls == cls) return row.speed;
    return kBaseCharGroundSpeed;
}

// Pawn.TurnTo runs at RotationRate.Yaw (50000 units/s on the cutscene cast);
// CutTurningTo returns when the turn is done.
inline constexpr float kTurnRadiansPerSecond = 50000.0F * 2 * std::numbers::pi_v<float> / 65536.0F;
[[nodiscard]] inline float TurnSeconds(float from_yaw, float to_yaw) {
    const float angle = std::abs(std::remainder(to_yaw - from_yaw, 2 * std::numbers::pi_v<float>));
    if (!std::isfinite(angle)) return .05F;
    return std::clamp(angle / kTurnRadiansPerSecond, .05F, 1.0F);
}

}  // namespace hpvr::quest::cutscene_cast
