#include "settings.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <initializer_list>
#include <system_error>
#include <utility>
#include <vector>

#include <SDL3/SDL_locale.h>

#include "../gpu/shim/aln_graphics.h"
#include "../gpu/shim/aln_input.h"
#include "aln_cheats.h"
#include "aln_frame_rate.h"
#include "aln_keys.h"
#include "aln_launcher.h"
#include "aln_resolution.h"
#include "game_files.h"
#include "game_process.h"
#include "net/online_version.h"
#include "online_settings.h"
#include "tearaway_pad_prompts.h"
#include "utf8.h"

namespace aln {
namespace {

constexpr ManagedSetting kBaseSettings[] = {
    {kShowLauncherKey, "1"},
    {kControllerPromptsKey, kDefaultControllerPrompts},
    {kTearawayControllerPromptsKey, kPromptsAuto},
    {AlnInput::GyroKey, "100"},
    {AlnInput::TouchKey, "100"},
    {AlnInput::MouseCameraKey, "100"},
    {kDisplayModeKey, "windowed"},
    {kWindowWidthKey, "1920"},
    {kWindowHeightKey, "1080"},
    {kMonitorKey, "1"},
    {kVSyncKey, "1"},
    {kPresentationKey, kDefaultPresentation},
    {kUpscaleKey, "off"},
    {kSharpenKey, "1"},
    {kSharpenStrengthKey, "75"},
    {kRenderResolutionKey, kNativeResolution},
    {kRenderScaleKey, "100"},
    {kAspectRatioKey, kDefaultAspectRatio},
    {kGraphicsCardKey, ""},
    {kAntiAliasingKey, "0"},
    {kAnisotropyKey, "0"},
    {kGpuWriteThroughKey, "0"},
    {kFrameRateKey, "60"},
    {frame_rate::kTearawayRateKey, "60"},
    {kGameplayFrameRateKey, kDefaultGameplayFrameRate},
    {kShowFpsTitleKey, "0"},
    {kShowResolutionTitleKey, "0"},
    {kShowFrameCounterKey, "0"},
    {kGameLanguageKey, kDefaultGameLanguage},
    {kUsGameLanguageKey, kDefaultGameLanguage},
    {kSkipIntroKey, "0"},
    {kAsianMenuButtonsKey, "0"},
    {kControllerOptionsMenuKey, "l3+r3"},
    {kVisualDiagKeyKey, ALN_VISUAL_DIAG_KEY_DEFAULT},
    {kDetailedLoggingKey, "1"},
    {kTraceImportsKey, "0"},
    {kAllowOverlayProgramsKey, "0"},
    {kOnlineEnabledKey, "0"},
    {kOnlineNameKey, net::kDefaultOnlineName},
    {kOnlineUdpPortKey, "0"},
    {kOnlineStunKey, net::kDefaultStunServers},
    {kConnectionTestPortKey, "0"},
    {kConnectionTestResultKey, ""},
    {kPingDisplayKey, "0"},
    {kLobbyVisibleKey, "0"},
    {kLauncherXKey, ""},
    {kLauncherYKey, ""},
    {kLauncherWidthKey, ""},
    {kLauncherHeightKey, ""},
    {kLauncherMaximizedKey, "0"},
    {kLauncherFullscreenKey, "0"},
};

constexpr std::string_view kPlacementKeys[] = {kLauncherXKey,         kLauncherYKey,         kLauncherWidthKey,
                                                kLauncherHeightKey,    kLauncherMaximizedKey, kLauncherFullscreenKey};

constexpr char kFileHeader[] =
    "# " TEARAWAY_PORT_NAME " user settings (written by the launcher; F11 saves the display mode).\n"
    "# Remove a line to use the default.\n";

const GameLanguageChoice* FindGameLanguage(std::string_view locale,
                                           std::span<const GameLanguageChoice> languages) {
    const auto end = languages.end();
    const auto found = std::find_if(languages.begin(), end,
                                    [locale](const GameLanguageChoice& language) { return locale == language.locale; });
    return found == end ? nullptr : &*found;
}

int SystemGameLanguage(std::span<const GameLanguageChoice> languages) {
    SDL_Locale** locales = SDL_GetPreferredLocales(nullptr);
    int ps4_id = 1; // English fallback when the system has no supported language.
    for (auto locale = locales; locale && *locale; ++locale) {
        std::string_view code = (*locale)->language;
        if (code == "nb" || code == "nn") {
            code = "no";
        }
        if (const auto* language = FindGameLanguage(code, languages)) {
            ps4_id = language->ps4_id;
            break;
        }
    }
    SDL_free(locales);
    return ps4_id;
}

void RemoveObsoleteSettings(const std::filesystem::path& file) {
    std::vector<std::string> lines;
    bool found = false;
    {
        std::ifstream in(file, std::ios::binary);
        for (std::string line; std::getline(in, line);) {
            std::string key, value;
            if (trg::ParseSettingLine(line, false, key, value) && key == kObsoleteRendererKey) {
                found = true;
                continue;
            }
            lines.push_back(std::move(line));
        }
    }
    if (!found) {
        return;
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    for (const std::string& line : lines) {
        out << line << '\n';
    }
}

} // namespace

std::span<const GameLanguageChoice> GameLanguagesForTitle(std::string_view title_id) {
    return title_id == TEARAWAY_US_TITLE_ID ? std::span<const GameLanguageChoice>(kUsGameLanguages)
                                            : std::span<const GameLanguageChoice>(kGameLanguages);
}

int ResolveGameLanguage(std::string_view locale, std::string_view title_id) {
    const auto languages = GameLanguagesForTitle(title_id);
    if (const auto* language = FindGameLanguage(locale, languages)) {
        return language->ps4_id;
    }
    return SystemGameLanguage(languages);
}

std::span<const ManagedSetting> ManagedSettings() {
    static const std::vector<ManagedSetting> settings = [] {
        static std::deque<std::string> default_names;
        std::vector<ManagedSetting> all(std::begin(kBaseSettings), std::end(kBaseSettings));
        for (const cheats::CheatInfo& cheat : cheats::kCheats) {
            if (cheats::Persisted(cheat.cheat)) {
                all.push_back({cheat.key, cheats::OffSaved(cheat.cheat)});
            }
        }
        for (const AlnKeyInfo& action : aln_key_actions) {
            char name[32];
            default_names.emplace_back(aln_key_name(action.default_scancode, name, sizeof(name)));
            all.push_back({action.ini_key, default_names.back()});
        }
        return all;
    }();
    return settings;
}

bool IsValidSetting(std::string_view key, std::string_view value) {
    const auto one_of = [&](std::initializer_list<std::string_view> values) {
        return std::find(values.begin(), values.end(), value) != values.end();
    };
    if (std::any_of(std::begin(aln_key_actions), std::end(aln_key_actions),
                    [&](const AlnKeyInfo& action) { return key == action.ini_key; })) {
        return aln_key_from_name(std::string(value).c_str()) != 0;
    }
    if (key == AlnInput::GyroKey || key == AlnInput::TouchKey || key == AlnInput::MouseCameraKey) {
        return std::to_string(AlnInput::Sensitivity(value)) == value;
    }
    if (key == kControllerPromptsKey || key == kTearawayControllerPromptsKey) {
        return (key == kTearawayControllerPromptsKey && value == kPromptsAuto) ||
               AlnParsePromptStyle(std::string(value).c_str(), nullptr) != 0;
    }
    if (key == kDisplayModeKey) {
        return one_of({"windowed", "borderless"});
    }
    if (key == kAnisotropyKey) {
        return one_of({"0", "2", "4", "8", "16"});
    }
    if (key == kFrameRateKey) {
        return one_of({"30", "60", "90", "120", "144", "165", "240", "0"});
    }
    if (key == kGameplayFrameRateKey) {
        return one_of({"30", "60"});
    }
    if (key == frame_rate::kTearawayRateKey) return one_of({"60", "120"});
    if (key == kGameLanguageKey || key == kUsGameLanguageKey) {
        const auto languages = GameLanguagesForTitle(key == kUsGameLanguageKey ? TEARAWAY_US_TITLE_ID : "");
        return value == kDefaultGameLanguage || FindGameLanguage(value, languages) != nullptr;
    }
    if (key == kControllerOptionsMenuKey) {
        return aln_options_shortcut_from_key(std::string(value).c_str()) >= 0;
    }
    if (key == kVisualDiagKeyKey) {
        return aln_visual_diag_key_find(std::string(value).c_str()) != nullptr;
    }
    if (key == kPresentationKey) {
        return std::any_of(std::begin(kPresentationChoices), std::end(kPresentationChoices),
                           [&](const PresentationChoice& choice) { return value == choice.key; });
    }
    if (key == kUpscaleKey) {
        const auto choices = AlnGraphics::UpscalerChoices(true);
        return std::any_of(choices.begin(), choices.end(),
                           [&](const AlnGraphics::UpscalerChoice& choice) { return value == choice.key; });
    }
    if (key == kRenderResolutionKey) {
        return std::any_of(std::begin(aln_resolutions), std::end(aln_resolutions),
                           [&](const AlnResolution& resolution) { return value == resolution.key; });
    }
    if (key == kRenderScaleKey) {
        return one_of({"100", "75", "50"});
    }
    if (key == kAspectRatioKey) {
        return std::any_of(std::begin(aln_aspect_ratios), std::end(aln_aspect_ratios),
                           [&](const AlnAspectRatio& aspect) { return value == aspect.key; });
    }
    if (IsOnlineSetting(key)) {
        return IsValidOnlineSetting(key, value);
    }
    for (const cheats::CheatInfo& cheat : cheats::kCheats) {
        if (cheats::Persisted(cheat.cheat) && key == cheat.key) {
            return std::any_of(cheat.choices.begin(), cheat.choices.end(),
                               [&](const cheats::Choice& choice) { return value == choice.saved; });
        }
    }
    return true;
}

bool OnlinePlayRequested(const LauncherSettings& settings) {
    net::OnlineConfig online = OnlineConfigOf(settings);
    net::apply_environment(online);
    return online.enabled;
}

namespace {

static_assert(std::string_view(cheats::kSessionCheatArgument) == ALN_SESSION_CHEAT_ARGUMENT);
std::array<std::atomic<int>, cheats::kCheatCount> g_session_cheats{};

} // namespace

int SessionCheatValue(cheats::Cheat cheat) {
    return cheats::Persisted(cheat) ? cheats::OffValue(cheat)
                                    : cheats::Listed(cheat, g_session_cheats[cheats::Index(cheat)].load());
}

void SetSessionCheatValue(cheats::Cheat cheat, int value) {
    if (!cheats::Persisted(cheat)) {
        g_session_cheats[cheats::Index(cheat)].store(cheats::Listed(cheat, value));
    }
}

void ClearSessionCheats() {
    for (std::atomic<int>& value : g_session_cheats) {
        value.store(0);
    }
}

std::vector<std::string> SessionCheatArguments(const LauncherSettings& settings) {
    std::vector<std::string> arguments;
    if (OnlinePlayRequested(settings)) {
        return arguments;
    }
    for (const cheats::CheatInfo& cheat : cheats::kCheats) {
        if (!cheats::Persisted(cheat.cheat) && !cheats::IsOff(cheat.cheat, SessionCheatValue(cheat.cheat))) {
            arguments.push_back(std::string(cheats::kSessionCheatArgument) + cheat.key);
        }
    }
    return arguments;
}

bool ApplySessionCheatArgument(std::string_view argument) {
    const std::string_view prefix = cheats::kSessionCheatArgument;
    if (argument.substr(0, prefix.size()) != prefix) {
        return false;
    }
    for (const cheats::CheatInfo& cheat : cheats::kCheats) {
        if (!cheats::Persisted(cheat.cheat) && argument.substr(prefix.size()) == cheat.key) {
            SetSessionCheatValue(cheat.cheat, cheat.choices.back().value);
            return true;
        }
    }
    return false;
}

bool TurnCheatsOff(trg::SettingsStore& settings) {
    bool changed = false;
    for (const cheats::CheatInfo& cheat : cheats::kCheats) {
        const std::string off = cheats::OffSaved(cheat.cheat);
        if (cheats::Persisted(cheat.cheat) && settings.Get(cheat.key, off) != off) {
            settings.Set(cheat.key, off);
            changed = true;
        }
    }
    return changed;
}

bool IsLauncherPlacementSetting(std::string_view key) {
    for (const std::string_view placement_key : kPlacementKeys) {
        if (placement_key == key) {
            return true;
        }
    }
    return false;
}

LauncherSettings::LauncherSettings(std::filesystem::path file) : file_(std::move(file)) {
    true_value = "1";
    false_value = "0";
    const trg::TextFileSettings stored(Utf8(file_));
    for (const ManagedSetting& setting : ManagedSettings()) {
        if (stored.Has(setting.key)) {
            saved_[std::string(setting.key)] = stored.Get(setting.key);
        }
    }
    if (!saved_.contains(kUpscaleKey) && stored.GetBool("fsr1", false)) {
        saved_.emplace(kUpscaleKey, "fsr1");
    }
    pending_ = saved_;
}

std::string LauncherSettings::Get(std::string_view key, std::string_view def) const {
    const auto it = pending_.find(key);
    if (it == pending_.end() || it->second.empty() || !IsValidSetting(key, it->second)) {
        return std::string(def);
    }
    return it->second;
}

void LauncherSettings::Set(std::string_view key, std::string value) {
    pending_[std::string(key)] = std::move(value);
}

bool LauncherSettings::Save() {
    Values changes;
    for (const auto& [key, value] : pending_) {
        const auto saved = saved_.find(key);
        if (saved == saved_.end() || saved->second != value) {
            changes.emplace(key, value);
        }
    }
    if (changes.empty()) {
        return true;
    }
    if (!WriteFile(changes)) {
        return false;
    }
    for (const auto& [key, value] : changes) {
        saved_[key] = value;
    }
    return true;
}

bool LauncherSettings::SaveNow(const Values& values) {
    if (!WriteFile(values)) {
        return false;
    }
    for (const auto& [key, value] : values) {
        saved_[key] = value;
        pending_[key] = value;
    }
    return true;
}

void LauncherSettings::ResetToDefaults() {
    for (const ManagedSetting& setting : ManagedSettings()) {
        if (!IsLauncherPlacementSetting(setting.key) && !IsOnlineSetting(setting.key)) {
            pending_[std::string(setting.key)] = std::string(setting.default_value);
        }
    }
}

bool LauncherSettings::WriteFile(const Values& changes) {
    std::error_code ec;
    std::filesystem::create_directories(file_.parent_path(), ec);
    if (!std::filesystem::exists(file_, ec)) {
        std::ofstream(file_) << kFileHeader;
    }
    RemoveObsoleteSettings(file_);
    trg::TextFileSettings file(Utf8(file_));
    for (const auto& [key, value] : changes) {
        file.Set(key, value);
    }
    return file.Save();
}

frame_rate::Config SavedFrameRate(const LauncherSettings& settings) {
    const int gameplay =
        aln_parse_gameplay_frame_rate(settings.Get(kGameplayFrameRateKey, kDefaultGameplayFrameRate).c_str());
    return {gameplay, std::atoi(settings.Get(kFrameRateKey, "60").c_str())};
}

void ChooseFrameRate(LauncherSettings& settings, const frame_rate::Choice& choice) {
    settings.Set(kGameplayFrameRateKey, std::to_string(choice.gameplay));
    settings.Set(kFrameRateKey, std::to_string(choice.presented));
}

bool LauncherWanted(bool game_ready, bool show_setting, bool shift_held, bool skip_once) {
    if (!game_ready) {
        return true;
    }
    return !skip_once && (shift_held || show_setting);
}

} // namespace aln

extern "C" int aln_render_resolution(const char* settings_file, const char* image_dir) {
    using namespace aln;
    const LauncherSettings settings(PathFromUtf8(settings_file ? settings_file : ""));
    const int index = aln_resolution_index(settings.Get(kRenderResolutionKey, kNativeResolution).c_str());
    return RenderResolutionName(BuildOfImageDir(image_dir), aln_resolutions[index]) ? index : 0;
}

extern "C" int aln_aspect_ratio(const char* settings_file, const char* image_dir) {
    using namespace aln;
    const LauncherSettings settings(PathFromUtf8(settings_file ? settings_file : ""));
    const int aspect = aln_aspect_index(settings.Get(kAspectRatioKey, kDefaultAspectRatio).c_str());
    return SupportsAspectRatio(BuildOfImageDir(image_dir), aln_aspect_ratios[aspect]) ? aspect : 0;
}

extern "C" int aln_controller_prompts_style(const char* settings_file) {
    using namespace aln;
    if (!settings_file || !*settings_file) {
        return ALN_PROMPTS_PLAYSTATION;
    }
    const LauncherSettings settings(PathFromUtf8(settings_file));
    int style = ALN_PROMPTS_PLAYSTATION;
    AlnParsePromptStyle(settings.Get(kControllerPromptsKey, kDefaultControllerPrompts).c_str(), &style);
    return style;
}

extern "C" TearawayPadPromptStyle aln_tearaway_pad_prompts_style(const char* settings_file) {
    using namespace aln;
    if (!settings_file || !*settings_file) {
        return TEARAWAY_PAD_PROMPTS_AUTO;
    }
    const LauncherSettings settings(PathFromUtf8(settings_file));
    int style;
    if (!AlnParsePromptStyle(settings.Get(kTearawayControllerPromptsKey, kPromptsAuto).c_str(), &style)) {
        return TEARAWAY_PAD_PROMPTS_AUTO;
    }
    return style == ALN_PROMPTS_XBOX ? TEARAWAY_PAD_PROMPTS_XBOX : TEARAWAY_PAD_PROMPTS_PLAYSTATION;
}

extern "C" int aln_skip_intro(const char* settings_file) {
    using namespace aln;
    if (!settings_file || !*settings_file) {
        return 0;
    }
    const LauncherSettings settings(PathFromUtf8(settings_file));
    return settings.GetBool(kSkipIntroKey, false) ? 1 : 0;
}

extern "C" int aln_game_language(const char* settings_file, const char* title_id) {
    using namespace aln;
    const std::string_view title = title_id ? title_id : "";
    if (settings_file && *settings_file) {
        const LauncherSettings settings(PathFromUtf8(settings_file));
        return ResolveGameLanguage(settings.Get(GameLanguageKeyForTitle(title), kDefaultGameLanguage), title);
    }
    return ResolveGameLanguage(kDefaultGameLanguage, title);
}

extern "C" const char* aln_game_language_locale(int ps4_language) {
    for (const auto& language : aln::kGameLanguages) {
        if (language.ps4_id == ps4_language) {
            return language.locale;
        }
    }
    for (const auto& language : aln::kUsGameLanguages) {
        if (language.ps4_id == ps4_language) {
            return language.voice_locale ? language.voice_locale : language.locale;
        }
    }
    return nullptr;
}

extern "C" int aln_gameplay_frame_rate(const char* settings_file) {
    using namespace aln;
    if (!settings_file || !*settings_file) {
        return aln_parse_gameplay_frame_rate(kDefaultGameplayFrameRate);
    }
    const LauncherSettings settings(PathFromUtf8(settings_file));
    return aln_parse_gameplay_frame_rate(settings.Get(kGameplayFrameRateKey, kDefaultGameplayFrameRate).c_str());
}

extern "C" int aln_tearaway_gameplay_rate(const char* settings_file) {
    const aln::LauncherSettings settings(aln::PathFromUtf8(settings_file ? settings_file : ""));
    return aln::frame_rate::TearawayRate(settings.Get(aln::frame_rate::kTearawayRateKey, "60"));
}

extern "C" int aln_asian_menu_buttons(const char* settings_file) {
    using namespace aln;
    if (!settings_file || !*settings_file) {
        return 0;
    }
    const LauncherSettings settings(PathFromUtf8(settings_file));
    return settings.GetBool(kAsianMenuButtonsKey, false) ? 1 : 0;
}

extern "C" void aln_saved_cheats(const char* settings_file, int* values, size_t count) {
    using namespace aln;
    static_assert(ALN_CHEAT_COUNT == cheats::kCheatCount);
    if (!values) {
        return;
    }
    const LauncherSettings settings(PathFromUtf8(settings_file ? settings_file : ""));
    const bool online = OnlinePlayRequested(settings);
    for (const cheats::CheatInfo& cheat : cheats::kCheats) {
        const size_t index = cheats::Index(cheat.cheat);
        if (index < count) {
            values[index] = online                           ? cheats::OffValue(cheat.cheat)
                            : !cheats::Persisted(cheat.cheat) ? SessionCheatValue(cheat.cheat)
                                                              : cheats::ValueFromSaved(cheat.cheat, settings.Get(cheat.key, cheats::OffSaved(cheat.cheat)));
        }
    }
}

extern "C" void aln_session_cheat_argument(const char* argument) {
    if (argument && aln::ApplySessionCheatArgument(argument)) {
        std::printf("Cheats: session choice from the launcher: %s\n", argument + std::strlen(aln::cheats::kSessionCheatArgument));
    }
}

extern "C" int aln_detailed_logging(const char* settings_file) {
    using namespace aln;
    if (!settings_file || !*settings_file) {
        return 1;
    }
    const LauncherSettings settings(PathFromUtf8(settings_file));
    return settings.GetBool(kDetailedLoggingKey, true) ? 1 : 0;
}

extern "C" int aln_trace_imports(const char* settings_file) {
    using namespace aln;
    if (!settings_file || !*settings_file) return 0;
    const LauncherSettings settings(PathFromUtf8(settings_file));
    return settings.GetBool(kDetailedLoggingKey, true) && settings.GetBool(kTraceImportsKey, false);
}

namespace aln {
namespace {

const char* OnOff(bool on) { return on ? "on" : "off"; }

} // namespace

std::string SettingsSummary(const LauncherSettings& settings, const GameBuild* build, const AlnRunSettings* run) {
    std::string out;
    const auto line = [&out](const std::string& text) { out += "Settings: " + text + "\n"; };
    const char* build_label = run ? run->game_build : build ? build->label : nullptr;
    line(TEARAWAY_PORT_NAME " v" + net::port_version() + ", " + net::host_platform() + ", game build " +
         (build_label ? build_label : "not a supported build"));
    net::OnlineConfig online = ReadOnlineConfig(settings.file());
    net::apply_environment(online);
    line(!online.enabled ? std::string("Online Play off")
                         : "Online Play on, online protocol " + std::to_string(net::kOnlineProtocolVersion) +
                               (online.lobby == net::kDefaultLobbyUrl ? std::string() : ", lobby override " + online.lobby) +
                               ", cheats locked for Online Play");
    if (build && IsTearawayTitle(build->title_id)) {
        line("Controller prompts " + settings.Get(kTearawayControllerPromptsKey, kPromptsAuto));
        line("Input sensitivity: gyro " + settings.Get(AlnInput::GyroKey, "100") +
             "%, virtual touchpad " + settings.Get(AlnInput::TouchKey, "100") +
             "%, mouse camera " + settings.Get(AlnInput::MouseCameraKey, "100") + "%");
    } else {
        line(std::string("Controller prompts ") + AlnPromptStyleLabel(aln_controller_prompts_style(Utf8(settings.file()).c_str())));
    }

    const std::string mode = settings.Get(kDisplayModeKey, "windowed");
    const frame_rate::Config rates = SavedFrameRate(settings);
    if (run && run->tearaway_active_hz) {
        out += std::string("Tearaway timing config: build=") + (build_label ? build_label : "unknown") +
               " requested=" + settings.Get(frame_rate::kTearawayRateKey, "60") + "Hz active=" +
               std::to_string(run->tearaway_active_hz) + "Hz presentation=" +
               (rates.presented ? std::to_string(rates.presented) : "unlimited") + " render=" +
               std::to_string(run->render_width) + "x" + std::to_string(run->render_height) +
               " scale=" + settings.Get(kRenderScaleKey, "100") + "% upscaler_requested=" +
               settings.Get(kUpscaleKey, "off") + " vsync=" + OnOff(settings.GetBool(kVSyncKey, true)) +
               " samples=" + (run->tearaway_timing_ready ? "on\n" : "unavailable\n");
    }
    if (build && build->frame_rate) {
        line("Frame rate " + frame_rate::Label(rates));
    } else {
        line(std::string(frame_rate::kPresentationLabel) + " " +
             (rates.presented == 0 ? "Unlimited" : std::to_string(rates.presented) + " FPS"));
    }
    line(std::string("Window ") + (mode == "borderless" ? "Borderless Fullscreen" : "Windowed") + ", frame counter " +
         OnOff(settings.GetBool(kShowFrameCounterKey, false)) + ", frame rate in title " +
         OnOff(settings.GetBool(kShowFpsTitleKey, false)) + ", render resolution in title " +
         OnOff(settings.GetBool(kShowResolutionTitleKey, false)));

    if (run) {
        line("Render resolution " + std::to_string(run->render_width) + "x" + std::to_string(run->render_height) + " (" +
             run->render_resolution + "), aspect ratio " + run->aspect_ratio);
    } else {
        line("Render resolution " + settings.Get(kRenderResolutionKey, kNativeResolution) + ", aspect ratio " +
             settings.Get(kAspectRatioKey, kDefaultAspectRatio));
    }

    line(std::string("Overlay programs ") +
         (kSeparateGameProcessAvailable ? OnOff(settings.GetBool(kAllowOverlayProgramsKey, false)) : "unsupported"));
    line(std::string("Skip Intro ") + OnOff(settings.GetBool(kSkipIntroKey, false)) + ", Asian Menu Buttons " +
         OnOff(settings.GetBool(kAsianMenuButtonsKey, false)) + ", Options menu shortcut " +
         settings.Get(kControllerOptionsMenuKey, aln_options_shortcut(ALN_OPTIONS_SHORTCUT_DEFAULT)->key) +
         ", Visual Diagnostics key " + settings.Get(kVisualDiagKeyKey, ALN_VISUAL_DIAG_KEY_DEFAULT));
    return out;
}

} // namespace aln

extern "C" void aln_log_settings_summary(const char* settings_file, const char* image_dir, const char* app0,
                                         const AlnRunSettings* run) {
    using namespace aln;
    const LauncherSettings settings(PathFromUtf8(settings_file ? settings_file : ""));
    (void)app0;
    const GameBuild* build = BuildOfImageDir(image_dir);
    std::fputs(SettingsSummary(settings, build, run).c_str(), stdout);
}
