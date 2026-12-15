// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "aln_graphics.h"
#include <cstdlib>

namespace AlnInput {

inline constexpr char GyroKey[] = "gyro_sensitivity";
inline constexpr char TouchKey[] = "touch_sensitivity";
inline constexpr char MouseCameraKey[] = "mouse_camera_sensitivity";
inline constexpr char GyroHelp[] = "Adjusts aiming with a controller's motion sensor.";
inline constexpr char TouchHelp[] = "Adjusts mouse drags and right-stick drawing. Taps and the physical touchpad stay unchanged.";
inline constexpr char MouseCameraHelp[] = "Click the mouse wheel to switch between looking around and drawing. This setting only changes how fast the camera turns.";
inline constexpr char MouseLookHelp[] = "Click the wheel to look around. Move the mouse to turn and left-click to jump or confirm (Cross).";
inline constexpr char MouseDrawHelp[] = "Start in drawing mode or click the wheel to return to it. Left-click to tap the touchpad or hold and drag to draw.";

inline constexpr const char* MouseModeNotice(bool camera, std::string_view locale) {
    if (locale == "it") {
        return camera ? "Muovi il mouse per girare la telecamera.\n"
                        "Clic sinistro per saltare o confermare.\n"
                        "Premi la rotellina per disegnare."
                      : "Muovi il mouse per spostare il cursore.\n"
                        "Clic sinistro per toccare, trascina per disegnare.\n"
                        "Premi la rotellina per la telecamera.";
    }
    return camera ? "Move the mouse to look around.\n"
                    "Left-click to jump or confirm.\n"
                    "Click the wheel to draw."
                  : "Move the mouse to position the pointer.\n"
                    "Left-click to tap or drag to draw.\n"
                    "Click the wheel to look around.";
}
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
