// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "aln_graphics.h"
#include <cstdlib>

namespace AlnInput {

inline constexpr char GyroKey[] = "gyro_sensitivity";
inline constexpr char TouchKey[] = "touch_sensitivity";
inline constexpr char GyroHelp[] = "Adjusts aiming with a controller's motion sensor.";
inline constexpr char TouchHelp[] = "Adjusts mouse drags and right-stick drawing. Taps and the physical touchpad stay unchanged.";
inline constexpr AlnGraphics::Choice Sensitivities[] = {
    {"50", "50%"}, {"75", "75%"}, {"100", "100%"}, {"125", "125%"},
    {"150", "150%"}, {"175", "175%"}, {"200", "200%"},
};

inline int Sensitivity(std::string_view value) {
    for (const auto& choice : Sensitivities) {
        if (value == choice.value) return std::atoi(choice.value.data());
    }
    return 100;
}

} // namespace AlnInput
