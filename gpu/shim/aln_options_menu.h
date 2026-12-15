// SPDX-License-Identifier: GPL-2.0-or-later
// The Options menu (F1 or the controller shortcut) and how its settings apply.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <iterator>
#include <span>
#include <string>
#include <string_view>

#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>

#include "aln_frame_pacing.h"
#include "aln_frame_rate_choice.h"
#include "aln_graphics.h"
#include "aln_menu_input.h"
#include "aln_options_shortcut.h"
#include "aln_settings.h"

namespace AlnOptions {

inline constexpr int kFrameCounterKey = ALN_FRAME_COUNTER_SCANCODE;
inline constexpr char kMenuKeyName[] = "F1";

// F1 opens and closes the menu, as it always did.
constexpr bool IsMenuKey(int scancode, unsigned) {
    return scancode == ALN_OPTIONS_MENU_SCANCODE;
}

// The configured key cannot toggle Visual Diagnostics: F1 and F2 are the game's, F9 belongs to pad recording while it is on.
constexpr bool VisualDiagKeyBlocked(int configured, bool pad_recording) {
    return configured == ALN_OPTIONS_MENU_SCANCODE || configured == ALN_FRAME_COUNTER_SCANCODE ||
           (pad_recording && configured == ALN_PAD_RECORD_SCANCODE);
}

// The Visual Diagnostics key alone (0: Off). With Ctrl, Alt or the system key held it stays the system's.
constexpr bool IsVisualDiagKey(int scancode, unsigned modifiers, int configured, bool pad_recording) {
    return configured != 0 && !VisualDiagKeyBlocked(configured, pad_recording) && scancode == configured &&
           (modifiers & (SDL_KMOD_SHIFT | SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) == 0;
}
inline constexpr char kTitle[] = "OPTIONS";

// The Controls page's "Options menu" value: the key, and the controller shortcut the launcher chose.
inline std::string MenuShortcutsText(const std::string& key_name, int shortcut) {
    const char* buttons = aln_options_shortcut(shortcut)->buttons_text;
    return buttons ? key_name + "  /  " + buttons : key_name + "  (Controller shortcut Off)";
}

enum class Page { Display, Graphics, Gameplay, Controls, Cheats };
inline constexpr std::array kPages{Page::Display, Page::Graphics, Page::Gameplay, Page::Controls, Page::Cheats};

struct PageList {
    std::array<Page, kPages.size()> pages{};
    size_t count = 0;
};

constexpr PageList VisiblePages(bool show_cheats) {
    PageList list;
    for (const Page page : kPages) {
        if (page != Page::Cheats || show_cheats) {
            list.pages[list.count++] = page;
        }
    }
    return list;
}

constexpr int PageIndex(const PageList& list, Page page) {
    for (size_t i = 0; i < list.count; ++i) {
        if (list.pages[i] == page) {
            return int(i);
        }
    }
    return -1;
}

// The index of the selected page, or of Controls when that page is no longer on offer.
constexpr int RecoverPage(const PageList& list, Page selected) {
    const int index = PageIndex(list, selected);
    return index >= 0 ? index : std::max(PageIndex(list, Page::Controls), 0);
}

constexpr const char* PageName(Page page) {
    switch (page) {
    case Page::Display: return "Display";
    case Page::Graphics: return "Graphics";
    case Page::Gameplay: return "Gameplay";
    case Page::Controls: return "Controls";
    case Page::Cheats: return "Cheats";
    }
    return "";
}

constexpr const char* PageNote(Page page) {
    switch (page) {
    case Page::Display:
        return "Set Window size, Monitor and Graphics card in the launcher.";
    case Page::Graphics:
        return "";
    case Page::Gameplay:
        return "Set Game language in the launcher.";
    case Page::Controls:
        return "Set keyboard bindings, controller shortcuts and hotkeys in the launcher.";
    case Page::Cheats:
        return "Session only: nothing here is saved to the launcher.";
    }
    return "";
}

inline constexpr int kDefaultWindowHeight = 1080;

inline constexpr char kRestartNote[] = "Some changes apply after a restart.";

// Live: the game reads it every frame. Restart: saved now, read once at the start.
enum class Apply { Live, Restart };

using AlnGraphics::Choice;

inline constexpr Choice kOffOn[] = {{"0", "Off"}, {"1", "On"}};
inline constexpr Choice kHiddenShown[] = {{"0", "Hidden"}, {"1", "Shown"}};
inline constexpr Choice kRenderResolutions[] = {{"native", "Native"}, {"480p", "480p"},   {"720p", "720p"},
                                                {"1440p", "1440p"},           {"1800p", "1800p"}, {"4K", "4K"}};
inline constexpr Choice kRenderScales[] = {{"100", "100%"}, {"75", "75%"}, {"50", "50%"}};
inline constexpr Choice kAspectRatios[] = {{"16:9", "16:9 Original"},
                                           {"16:10", "16:10"},
                                           {"21:9", "21:9 Ultrawide"},
                                           {"32:9", "32:9 Super Ultrawide"},
                                           {"4:3", "4:3"},
                                           {"5:4", "5:4"}};
inline constexpr Choice kTearawayAspects[] = {{"16:9", "16:9 Original"},
                                              {"21:9", "21:9 Ultrawide (Experimental)"}};
inline constexpr auto kUpscaling = [] {
#ifdef _WIN32
    constexpr auto modes = AlnGraphics::UpscalerChoices(true);
#else
    constexpr auto modes = AlnGraphics::UpscalerChoices(false);
#endif
    std::array<Choice, modes.size()> choices{};
    for (size_t i = 0; i < choices.size(); ++i) {
        choices[i] = {modes[i].key, modes[i].MenuLabel()};
    }
    return choices;
}();
inline constexpr Choice kAntiAliasing[] = {{"0", "Off"}, {"1", "SMAA"}};
inline constexpr Choice kDisplayModes[] = {{"windowed", "Windowed"}, {"borderless", "Borderless Fullscreen"}};
inline constexpr Choice kPresentations[] = {{"letterbox", "Letterbox"}, {"stretch", "Stretch"}};
inline constexpr Choice kAnisotropy[] = {{"0", "Game"}, {"2", "2x"}, {"4", "4x"}, {"8", "8x"}, {"16", "16x"}};
inline constexpr auto kFrameRates = [] {
    std::array<Choice, std::size(aln::frame_rate::kChoices)> choices{};
    for (size_t i = 0; i < choices.size(); ++i) {
        choices[i] = {aln::frame_rate::kChoices[i].id, aln::frame_rate::kChoices[i].label};
    }
    return choices;
}();
inline constexpr auto kPresentationRates = [] {
    std::array<Choice, std::size(aln::frame_rate::kPresentationChoices)> choices{};
    for (size_t i = 0; i < choices.size(); ++i) {
        choices[i] = {aln::frame_rate::kPresentationChoices[i].id, aln::frame_rate::kPresentationChoices[i].label};
    }
    return choices;
}();
inline constexpr Choice kStrengths[] = {
    {"0", "0%"},   {"5", "5%"},   {"10", "10%"}, {"15", "15%"}, {"20", "20%"}, {"25", "25%"}, {"30", "30%"},
    {"35", "35%"}, {"40", "40%"}, {"45", "45%"}, {"50", "50%"}, {"55", "55%"}, {"60", "60%"}, {"65", "65%"},
    {"70", "70%"}, {"75", "75%"}, {"80", "80%"}, {"85", "85%"}, {"90", "90%"}, {"95", "95%"}, {"100", "100%"}};

enum class Id {
    DisplayMode,
    VSync,
    AspectRatio,
    RenderResolution,
    RenderScale,
    Presentation,
    Upscaling,
    Sharpening,
    SharpeningStrength,
    AntiAliasing,
    TextureFiltering,
    GpuPerformance,
    TearawayGameplayRate,
    FrameRate,
    FrameRateInTitle,
    ResolutionInTitle,
    FrameCounter,
    SkipIntro,
    GyroSensitivity,
    TouchSensitivity,
    MouseCameraSensitivity,
};

struct Setting {
    Id id;
    Page page;
    const char* key; ///< the settings file key
    const char* label;
    const char* help;
    Apply apply;
    std::span<const Choice> choices;
    unsigned feature = 0; ///< capability required by the row
};

inline constexpr Setting kSettings[] = {
    {Id::DisplayMode, Page::Display, "display_mode", "Display mode",
     "Borderless Fullscreen fills the monitor.", Apply::Live, kDisplayModes},
    {Id::VSync, Page::Display, "vsync", "VSync",
     "On synchronizes with the display. Off uses a lower latency mode when the display supports it.", Apply::Live, kOffOn},
    {Id::AspectRatio, Page::Display, "aspect_ratio", "Aspect Ratio",
     "The shape the game renders in. The saved window width follows it.", Apply::Restart,
     kAspectRatios, AlnSettings::RenderResolution | AlnSettings::TearawayDisplay},
    {Id::RenderResolution, Page::Graphics, "render_resolution", "Render resolution",
     AlnGraphics::RenderResolutionHelp,
     Apply::Restart, kRenderResolutions, AlnSettings::RenderResolution | AlnSettings::TearawayDisplay},
    {Id::RenderScale, Page::Graphics, "render_scale", "Render scale",
     "Reduces the 3D resolution while keeping the HUD at the game's output size.",
     Apply::Restart, kRenderScales, AlnSettings::SceneScale},
    {Id::Presentation, Page::Display, "presentation", "Presentation",
     "How the picture fits a window or display with a different aspect ratio.", Apply::Live, kPresentations},
    {Id::Upscaling, Page::Graphics, "upscaler", "Upscaling",
     "FSR 3.1 uses Render scale. DLSS modes set it automatically and apply after a restart.",
     Apply::Live, kUpscaling, AlnSettings::VulkanPresentation},
    {Id::Sharpening, Page::Graphics, "rcas", "Sharpening",
     "Sharpens the upscaled scene or the native-size picture.",
     Apply::Live, kOffOn, AlnSettings::VulkanPresentation},
    {Id::SharpeningStrength, Page::Graphics, "rcas_strength", "Sharpening strength", "How strong the sharpening is.",
     Apply::Live, kStrengths, AlnSettings::VulkanPresentation},
    {Id::AntiAliasing, Page::Graphics, "smaa", "Anti-aliasing",
     "SMAA smooths jagged edges on the finished picture, at a small cost in speed.",
     Apply::Live, kAntiAliasing, AlnSettings::VulkanPresentation},
    {Id::TextureFiltering, Page::Graphics, "anisotropy", "Texture filtering",
     "Sharper textures seen at an angle. Game uses the game's own filtering.", Apply::Restart, kAnisotropy},
    {Id::GpuPerformance, Page::Graphics, "gpu_write_through", "GPU Performance (Experimental)",
     "May reduce slowdowns during gameplay. Disable it if you notice issues.",
     Apply::Restart, kOffOn, AlnSettings::VulkanPresentation},
    {Id::TearawayGameplayRate, Page::Gameplay, aln::frame_rate::kTearawayRateKey, aln::frame_rate::kTearawayRateLabel,
     aln::frame_rate::kTearawayRateHelp, Apply::Restart, AlnGraphics::TearawayGameplayRates, AlnSettings::TearawayFrameClock},
    // Presentation applies live; the gameplay rate it also saves waits for the next start (Options::Choose).
    {Id::FrameRate, Page::Gameplay, "frame_rate", "Frame rate", aln::frame_rate::kHelp, Apply::Live, kFrameRates},
    {Id::FrameRateInTitle, Page::Gameplay, "show_fps_title", "Frame rate in title",
     "Shows the frame rate in the window title.", Apply::Live, kOffOn},
    {Id::ResolutionInTitle, Page::Gameplay, "show_resolution_title", "Render resolution in title",
     "Shows the game's render resolution in the window title.", Apply::Live, kOffOn},
    {Id::FrameCounter, Page::Gameplay, "show_fps", "Frame counter",
     "Shows the game's frame rate and frame time in a corner of the game, and the presented rate when it differs. F2 "
     "also switches it for this session.",
     Apply::Live, kHiddenShown},
    {Id::SkipIntro, Page::Gameplay, "skip_intro", "Skip Intro",
     "Skip startup videos and go directly to the title screen.", Apply::Restart, kOffOn, AlnSettings::SkipIntro},
    {Id::GyroSensitivity, Page::Controls, AlnInput::GyroKey, "Gyro sensitivity",
     AlnInput::GyroHelp, Apply::Live, AlnInput::Sensitivities},
    {Id::TouchSensitivity, Page::Controls, AlnInput::TouchKey, "Virtual touchpad sensitivity",
     AlnInput::TouchHelp, Apply::Live, AlnInput::Sensitivities},
    {Id::MouseCameraSensitivity, Page::Controls, AlnInput::MouseCameraKey, "Mouse camera sensitivity",
     AlnInput::MouseCameraHelp, Apply::Live, AlnInput::Sensitivities},
};

constexpr const Setting& SettingOf(Id id) {
    return kSettings[size_t(id)];
}

inline Setting SettingOf(Id id, const AlnSettings::Values& values) {
    if ((id == Id::AspectRatio || id == Id::RenderResolution) && !(values.features.load() & AlnSettings::RenderResolution)) {
        Setting setting = SettingOf(id);
        setting.choices = id == Id::AspectRatio ? std::span<const Choice>(kTearawayAspects)
                                                : std::span<const Choice>(AlnGraphics::TearawayRenderResolutions);
        return setting;
    }
#ifdef _WIN32
    if (id == Id::Upscaling && !(values.features.load() & AlnSettings::SceneScale)) {
        Setting setting = SettingOf(id);
        setting.choices = setting.choices.first(AlnGraphics::UpscalerChoices(false).size());
        return setting;
    }
#endif
    if (id != Id::FrameRate) return SettingOf(id);
    constexpr Setting presentation{
        Id::FrameRate, Page::Gameplay, "frame_rate", aln::frame_rate::kPresentationLabel,
        aln::frame_rate::kPresentationHelp, Apply::Live, kPresentationRates,
    };
    const unsigned features = values.features;
    Setting setting = (features & AlnSettings::GameplayFrameRate) ? SettingOf(id) : presentation;
    if (!(features & AlnSettings::VulkanPresentation)) setting.choices = setting.choices.first(2);
    return setting;
}

constexpr bool SettingsInOrder() {
    for (size_t i = 0; i < std::size(kSettings); ++i) {
        if (size_t(kSettings[i].id) != i) {
            return false;
        }
    }
    return true;
}
static_assert(SettingsInOrder());

inline constexpr char kIndicatorTitle[] = "VISUAL DIAGNOSTICS ON";
inline constexpr char kIndicatorDetail[] = "Recording diagnostic telemetry";

inline int ChoiceIndex(const Setting& setting, std::string_view value) {
    for (size_t i = 0; i < setting.choices.size(); ++i) {
        if (setting.choices[i].value == value) {
            return int(i);
        }
    }
    return -1;
}

inline std::string Current(const AlnSettings::Values& v, Id id) {
    const auto flag = [](bool on) { return std::string(on ? "1" : "0"); };
    switch (id) {
    case Id::DisplayMode:
        return std::string(AlnGraphics::DisplayModeKeys[size_t(std::clamp(v.display_mode.load(), 0,
                                                                          int(AlnGraphics::DisplayModeCount) - 1))]);
    case Id::VSync: return flag(v.vsync);
    case Id::AspectRatio: return std::string(AlnGraphics::ParseAspectRatio(v.aspect_ratio).key);
    case Id::RenderResolution: return std::string(AlnGraphics::ParseRenderResolution(v.render_resolution));
    case Id::RenderScale: return std::to_string(v.render_scale);
    case Id::Presentation:
        return std::string(AlnGraphics::PresentationKeys[size_t(std::clamp(v.presentation.load(), 0,
                                                                           int(AlnGraphics::PresentationCount) - 1))]);
    case Id::Upscaling: return AlnGraphics::UpscalerKey(v.upscaler);
    case Id::Sharpening: return flag(v.rcas);
    case Id::SharpeningStrength: return std::to_string(v.rcas_strength.load());
    case Id::AntiAliasing: return flag(v.smaa);
    case Id::TextureFiltering: return std::to_string(v.anisotropy.load());
    case Id::GpuPerformance: return flag(v.gpu_write_through);
    case Id::TearawayGameplayRate: return std::to_string(v.tearaway_gameplay_rate);
    case Id::FrameRate: {
        if (!(v.features.load() & AlnSettings::GameplayFrameRate)) return std::to_string(v.frame_rate.load());
        // A pair no choice stores shows as its own description and is kept until a choice is made.
        const aln::frame_rate::Config running{v.gameplay_frame_rate.load(), v.frame_rate.load()};
        const aln::frame_rate::Choice* choice = aln::frame_rate::ChoiceOf(running);
        return choice ? std::string(choice->id) : aln::frame_rate::Label(running);
    }
    case Id::FrameRateInTitle: return flag(v.show_fps_title);
    case Id::ResolutionInTitle: return flag(v.show_resolution_title);
    case Id::FrameCounter: return flag(v.show_fps);
    case Id::SkipIntro: return flag(v.skip_intro);
    case Id::GyroSensitivity: return std::to_string(v.gyro_sensitivity.load());
    case Id::TouchSensitivity: return std::to_string(v.touch_sensitivity.load());
    case Id::MouseCameraSensitivity: return std::to_string(v.mouse_camera_sensitivity.load());
    }
    return {};
}

// Whether the running game build supports the setting; the menu shows no row for one it does not.
inline bool Available(const Setting& setting, const AlnSettings::Values& v) {
    if (setting.id == Id::RenderScale && AlnGraphics::IsDlss(v.upscaler)) {
        return false;
    }
    if ((setting.id == Id::Sharpening || setting.id == Id::SharpeningStrength) &&
        AlnGraphics::IsDlss(v.upscaler) &&
        AlnGraphics::IsDlss(v.active_temporal_upscaler.load(std::memory_order_relaxed))) {
        return false;
    }
    if (setting.id == Id::SharpeningStrength && !v.rcas) {
        return false;
    }
    return setting.feature == 0 || (v.features.load() & setting.feature) != 0;
}

// What the video core and the window read each frame. Only called for Live settings.
inline void ApplyLive(AlnSettings::Values& v, Id id, std::string_view value) {
    const bool on = value == "1";
    switch (id) {
    case Id::DisplayMode: v.display_mode = AlnGraphics::ParseDisplayMode(value); break;
    case Id::VSync: v.vsync = on; break;
    case Id::Presentation: v.presentation = AlnGraphics::ParsePresentation(value); break;
    case Id::Upscaling: v.upscaler = AlnGraphics::ParseUpscaler(value); break;
    case Id::Sharpening: v.rcas = on; break;
    case Id::SharpeningStrength: v.rcas_strength = AlnGraphics::ParseRcasStrength(std::atoi(std::string(value).c_str())); break;
    case Id::AntiAliasing: v.smaa = on; break;
    case Id::FrameRate:
        if (!(v.features.load() & AlnSettings::GameplayFrameRate)) {
            v.frame_rate = AlnFramePacing::ParseFrameRate(std::string(value));
        } else if (const aln::frame_rate::Choice* choice = aln::frame_rate::Find(value)) {
            v.frame_rate = choice->presented;
        }
        break;
    case Id::FrameRateInTitle: v.show_fps_title = on; break;
    case Id::ResolutionInTitle: v.show_resolution_title = on; break;
    case Id::FrameCounter: v.show_fps = on; break;
    case Id::GyroSensitivity: v.gyro_sensitivity = AlnInput::Sensitivity(value); break;
    case Id::TouchSensitivity: v.touch_sensitivity = AlnInput::Sensitivity(value); break;
    case Id::MouseCameraSensitivity: v.mouse_camera_sensitivity = AlnInput::Sensitivity(value); break;
    case Id::AspectRatio:
    case Id::RenderResolution:
    case Id::RenderScale:
    case Id::TextureFiltering:
    case Id::GpuPerformance:
    case Id::TearawayGameplayRate:
    case Id::SkipIntro: break;
    }
}

struct Outcome {
    bool changed = false;
    bool saved = true;
};

// The menu's settings over the running session: a Live choice changes the values the game reads and a Restart choice
// waits until restart. Both save to the user settings.
class Options {
public:
    explicit Options(AlnSettings::Values& values) : values_(values) {}

    std::string Shown(Id id) const {
        const std::string& pending = pending_[size_t(id)];
        return pending.empty() ? Current(values_, id) : pending;
    }

    bool Pending(Id id) const { return !pending_[size_t(id)].empty(); }

    bool RestartPending() const {
        for (const std::string& pending : pending_) {
            if (!pending.empty()) {
                return true;
            }
        }
        return false;
    }

    Outcome Choose(Id id, std::string_view value) {
        const Setting setting = SettingOf(id, values_);
        if (!Available(setting, values_) || ChoiceIndex(setting, value) < 0 || Shown(id) == value) {
            return {};
        }
        if (id == Id::FrameRate && (values_.features.load() & AlnSettings::GameplayFrameRate)) {
            ApplyLive(values_, id, value);
            const int gameplay = aln::frame_rate::Find(value)->gameplay;
            pending_[size_t(id)] = gameplay == values_.gameplay_frame_rate ? std::string() : std::string(value);
        } else if (setting.apply == Apply::Live &&
                   !(id == Id::Upscaling &&
                     (AlnGraphics::IsDlss(AlnGraphics::ParseUpscaler(value)) || AlnGraphics::IsDlss(values_.upscaler)))) {
            pending_[size_t(id)].clear();
            ApplyLive(values_, id, value);
        } else {
            pending_[size_t(id)] = value == Current(values_, id) ? std::string() : std::string(value);
        }
        return {true, AlnSettings::SaveEntries(EntriesFor(setting, value))};
    }

    Outcome Step(Id id, int step) {
        const Setting setting = SettingOf(id, values_);
        const int next = aln::menu::StepChoice(ChoiceIndex(setting, Shown(id)), int(setting.choices.size()), step);
        return next < 0 ? Outcome{} : Choose(id, setting.choices[size_t(next)].value);
    }

    Outcome Cycle(Id id) {
        const Setting setting = SettingOf(id, values_);
        const int next = aln::menu::NextChoiceWrapping(ChoiceIndex(setting, Shown(id)), int(setting.choices.size()));
        return next < 0 ? Outcome{} : Choose(id, setting.choices[size_t(next)].value);
    }

private:
    // A frame rate saves both of its keys in one write. An aspect ratio also saves the window width that keeps the
    // window the same height, as the launcher does.
    AlnSettings::Entries EntriesFor(const Setting& setting, std::string_view value) const {
        if (setting.id == Id::FrameRate && (values_.features.load() & AlnSettings::GameplayFrameRate)) {
            const aln::frame_rate::Choice& choice = *aln::frame_rate::Find(value);
            return {{"gameplay_frame_rate", std::to_string(choice.gameplay)},
                    {"frame_rate", std::to_string(choice.presented)}};
        }
        AlnSettings::Entries entries{{setting.key, std::string(value)}};
        if (setting.id == Id::AspectRatio) {
            const int height = values_.requested_height > 0 ? values_.requested_height.load() : kDefaultWindowHeight;
            entries.emplace_back("window_width",
                                 std::to_string(AlnGraphics::WindowWidthFor(height, AlnGraphics::ParseAspectRatio(value))));
        }
        return entries;
    }

    AlnSettings::Values& values_;
    std::array<std::string, std::size(kSettings)> pending_;
};

} // namespace AlnOptions
