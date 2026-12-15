// SPDX-License-Identifier: GPL-2.0-or-later
// Cursor visibility from the last meaningful gameplay input device.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>

namespace AlnCursor {

enum class Device { Mouse, Keyboard, Controller };

struct Stick {
    std::uint8_t x = 128, y = 128;
};

// Keep a short window of motion so fast mouse reports survive until the next pad read.
// The game may read a pad many times per frame. Only the window thread advances time.
class MouseLook {
public:
    Stick Sample(std::uint64_t ms, float dx, float dy, int sensitivity) {
        const auto elapsed = std::min<std::uint64_t>(ms - last_, motion_.size());
        for (std::uint64_t i = 0; i < elapsed; ++i) {
            motion_[(ms - i) % motion_.size()] = {};
        }
        last_ = ms;
        auto& current = motion_[ms % motion_.size()];
        current.x += dx;
        current.y += dy;
        float x = 0, y = 0;
        for (auto delta : motion_) {
            x += delta.x;
            y += delta.y;
        }
        // Full deflection at 1,000 counts/s at 100%. Limit diagonals to the stick circle.
        const float full = float(motion_.size()) * 100.0f / sensitivity;
        const float scale = 127.5f / std::max(full, std::sqrt(x * x + y * y));
        return {std::uint8_t(std::lround(127.5f + x * scale)),
                std::uint8_t(std::lround(127.5f + y * scale))};
    }

private:
    struct Delta { float x, y; };
    std::array<Delta, 24> motion_{};
    std::uint64_t last_ = 0;
};

class State {
public:
    // gameplay: the game window is accepting input (false in the launcher).
    // overlay: a mouse-driven UI is open and needs the cursor.
    // Returns the new visibility when it changes, otherwise nullopt.
    std::optional<bool> Update(bool gameplay, bool focused, bool overlay) {
        if (!gameplay) {
            device_ = Device::Mouse;
            device_before_overlay_ = Device::Mouse;
            overlay_ = false;
        } else if (overlay && !overlay_) {
            device_before_overlay_ = device_;
            overlay_ = true;
        } else if (!overlay && overlay_) {
            device_ = device_before_overlay_;
            overlay_ = false;
        }
        const bool visible = !gameplay || !focused || overlay || device_ == Device::Mouse;
        if (visible == visible_) {
            return std::nullopt;
        }
        visible_ = visible;
        return visible;
    }

    void MouseMoved() { device_ = Device::Mouse; }
    void MouseButtonPressed() { device_ = Device::Mouse; }
    void MouseWheelMoved() { device_ = Device::Mouse; }
    void KeyboardActivity() { device_ = Device::Keyboard; }
    void ControllerActivity() { device_ = Device::Controller; }

    Device LastDevice() const { return device_; }
    bool Visible() const { return visible_; }

private:
    Device device_ = Device::Mouse;
    Device device_before_overlay_ = Device::Mouse;
    bool overlay_ = false;
    bool visible_ = true;
};

// A key press that counts as gameplay input: not a repeat, and not a host shortcut.
constexpr bool IsGameplayKey(bool repeat, bool host_shortcut) {
    return !repeat && !host_shortcut;
}

// Sum signed motion so pointer jitter doesn't replace controller prompts. A slow
// deliberate move still counts even when each high-rate report is only one pixel.
class MouseActivityFilter {
public:
    bool Moved(std::uint64_t ms, float dx, float dy) {
        if (ms - start_ > 180) {
            start_ = ms;
            x_ = y_ = 0;
        }
        x_ += dx;
        y_ += dy;
        if (x_ * x_ + y_ * y_ < 36) return false;
        *this = {};
        return true;
    }

private:
    std::uint64_t start_ = 0;
    float x_ = 0, y_ = 0;
};

// Stick threshold in the gamepad's raw -32768..32767 units.
inline constexpr int kStickDeadzone = 7849;
// Trigger threshold in the runtime's 0..255 trigger units; above it the game sees L2/R2 pressed.
inline constexpr int kTriggerThreshold = 30;

struct ControllerState {
    std::uint32_t buttons = 0;
    int left_x = 0, left_y = 0, right_x = 0, right_y = 0;
    int left_trigger = 0, right_trigger = 0;
};

// Reports only the start of meaningful controller input, not a held button,
// stick, or trigger, so mouse movement is not overridden by input already down.
class ControllerActivityFilter {
public:
    bool Update(const ControllerState& state) {
        bool started = (state.buttons & ~buttons_) != 0;
        buttons_ = state.buttons;
        started |= StickCrossed(state.left_x, left_x_);
        started |= StickCrossed(state.left_y, left_y_);
        started |= StickCrossed(state.right_x, right_x_);
        started |= StickCrossed(state.right_y, right_y_);
        started |= TriggerCrossed(state.left_trigger, left_trigger_);
        started |= TriggerCrossed(state.right_trigger, right_trigger_);
        return started;
    }

private:
    static bool StickCrossed(int value, bool& was_active) {
        const bool active = std::abs(value) >= kStickDeadzone;
        const bool started = active && !was_active;
        was_active = active;
        return started;
    }

    static bool TriggerCrossed(int value, bool& was_active) {
        const bool active = value / 128 > kTriggerThreshold; // raw 0..32767 to 0..255
        const bool started = active && !was_active;
        was_active = active;
        return started;
    }

    std::uint32_t buttons_ = 0;
    bool left_x_ = false, left_y_ = false, right_x_ = false, right_y_ = false;
    bool left_trigger_ = false, right_trigger_ = false;
};

} // namespace AlnCursor
