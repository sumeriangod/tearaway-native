#include "aln_launcher.h"
#include "startup_phase.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cfloat>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <imgui.h>

#include "trg/headers.h"
#include "trg/launcher.h"
#include "trg/platform.h"

#include "addon_install.h"
#include "aln_cheats.h"
#include "cheats_page.h"
#include "aln_png.h"
#include "aln_displays.h"
#include "aln_graphics.h"
#include "aln_input.h"
#include "aln_menu_buttons.h"
#include "aln_resolution.h"
#include "dlc_page.h"
#ifdef _WIN32
#include "dlss_install.h"
#endif
#include "game_files.h"
#include "game_install.h"
#include "game_process.h"
#include "graphics_cards.h"
#include "header_art.h"
#include "host.h"
#include "incident_page.h"
#include "install_source.h"
#include "launcher_quit.h"
#include "localization/ui_text.h"
#include "log_scrubber.h"
#include "options.h"
#include "package_browser.h"
#include "page_icons.h"
#include "paths.h"
#include "pipeline_report.h"
#include "placement.h"
#include "play_gate.h"
#include "profile_tools.h"
#include "online_page.h"
#include "online_settings.h"
#include "online_view.h"
#include "problem_dialog.h"
#include "recomplauncher.h"
#include "settings.h"
#include "shift_key.h"
#include "skip_intro.h"
#include "startup_timing.h"
#include "trophy_page.h"
#include "update_config.h"
#include "updater/update_platform.h"
#include "updater/update_ui.h"
#include "utf8.h"

#ifndef ALN_PORT_VERSION
#define ALN_PORT_VERSION "unknown"
#endif
#define ALN_TRG_LAUNCHER_VERSION "1.1.0"

// Dear ImGui's SDL3 backend; it is not declared in its header.
ImGuiKey ImGui_ImplSDL3_KeyEventToImGuiKey(SDL_Keycode keycode, SDL_Scancode scancode);

namespace aln {
namespace {

const char* TranslateLauncherText(const char* english) { return Tr(english); }

ImVec4 Rgb(int red, int green, int blue) { return ImVec4(red / 255.0f, green / 255.0f, blue / 255.0f, 1.0f); }

const ImVec4 kAccent = Rgb(0x76, 0xC9, 0x89);
const ImVec4 kActionHover = Rgb(0x93, 0xD6, 0xA0);
const ImVec4 kActionPressed = Rgb(0x5F, 0xA7, 0x6D);
const ImVec4 kActionEdge = Rgb(0xA8, 0xDC, 0x9C);
const ImVec4 kActionLink = Rgb(0xB1, 0xE6, 0xAF);
constexpr double kPlayFeedbackSeconds = 0.4;
constexpr char kInstallUpdateTitle[] = "Select your Tearaway Unfolded update package";
constexpr char kInstallDlcTitle[] = "Select your Tearaway Unfolded DLC package";
constexpr char kInstallDlcFolderTitle[] = "Select folder containing Tearaway Unfolded DLC packages";
constexpr char kRuntimeAuthorUrl[] = "https://github.com/saulob";

ImGuiKey ImGuiKeyOf(int scancode) {
    const SDL_Keycode keycode = SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(scancode), SDL_KMOD_NONE, false);
    return ImGui_ImplSDL3_KeyEventToImGuiKey(keycode, static_cast<SDL_Scancode>(scancode));
}

// The physical key behind a key ImGui reported; 0 when none is bindable.
int ScancodeOf(ImGuiKey key) {
    for (int scancode = 1; scancode < SDL_SCANCODE_COUNT; ++scancode) {
        if (aln_key_bindable(scancode) && ImGuiKeyOf(scancode) == key) {
            return scancode;
        }
    }
    return 0;
}
std::string GameFilesHelp() {
    return Tr("Select your own legally obtained Tearaway Unfolded PKG, or an already extracted game folder (the one with "
              "eboot.bin, sce_module and sce_sys). Supported: ") +
           SupportedBuildsText() +
           Tr(". Install a complete EU 1.04 PKG, an EU or USA 1.00 base PKG, or a complete extracted folder "
              "for any supported copy. "
              "Reinstalling keeps your saves and settings.");
}
constexpr char kUpdateHelp[] =
    "Optional. Select the update package (.pkg) of the installed game: it is checked, laid over the base game and "
    "activated. The base game stays installed, and saves and settings are kept.";
#ifdef _WIN32
constexpr char kShowLauncherHelp[] = "Off starts the game directly. Hold Shift while starting to bring it back.";
#else
constexpr char kShowLauncherHelp[] =
    "Off starts the game directly. Hold Shift while starting, or start the program with --launcher, to bring it back.";
#endif
constexpr char kWindowSizeHelp[] =
    "Sets the size of the game window in pixels. Choose the render resolution on the Graphics page.";
constexpr char kGraphicsCardHelp[] =
    "Selects which graphics card renders the game. If the selected card is no longer available, the first available "
    "card is used.";
constexpr char kMonitorHelp[] = "The display the game opens on.";
constexpr char kVSyncHelp[] = "On prevents tearing. Off allows it, for the lowest latency and G-Sync/FreeSync.";
constexpr char kPresentationHelp[] =
    "Controls how the rendered image fits a window or display with a different aspect ratio.";
constexpr char kUpscaleHelp[] =
    "FSR 3.1 uses Render scale. DLSS modes require a compatible NVIDIA RTX GPU and use FSR 3.1 if unavailable.";
constexpr char kSharpenHelp[] =
    "Sharpens the upscaled scene or the native-size picture.";
constexpr char kAspectRatioHelp[] =
    "Sets the shape of the render target and the Window size choices. Shapes other than 16:9 are experimental: the "
    "game's HUD and menus are laid out for 16:9.";
constexpr char kControllerPromptsHelp[] =
    "PlayStation keeps the game's original symbols. Xbox shows Xbox buttons and an Xbox controller. Applies after a restart.";
constexpr char kAntiAliasingHelp[] =
    "SMAA smooths jagged edges on the finished picture, at a small cost in performance.";
constexpr char kGpuPerformanceHelp[] =
    "May reduce slowdowns during gameplay. If you notice issues, turn it Off and restart the game.";
constexpr char kAnisotropyHelp[] =
    "Sharper textures on floors and walls seen at an angle. Game uses the game's own filtering.";
constexpr char kShowFpsTitleHelp[] =
    "Shows the game's frame rate in the window title: Tearaway Unfolded | FPS: 60.00. When the window shows a different "
    "number of frames (30, repeats) it follows in brackets: FPS: 60.00 (presented 144.00)";
constexpr char kShowResolutionTitleHelp[] =
    "Shows the game's render resolution in the window title: Tearaway Unfolded | 1920x1080";
constexpr char kFrameCounterHelp[] =
    "Shows the game's frame rate and frame time in a corner of the game, and the presented rate when it differs.";
constexpr char kSkipIntroHelp[] = "Skip startup videos and go directly to the title screen";
constexpr char kAsianMenuButtonsHelp[] =
    "Off: %s confirms and %s cancels in menus. On: %s confirms and %s cancels, as in the Asian release. Gameplay "
    "controls do not change. Applies at the next game start.";
constexpr char kOptionsMenuShortcutHelp[] =
    "Choose the controller buttons that open and close the port menu. Applies at the next game start.";
constexpr char kVisualDiagKeyHelp[] =
    "Starts and stops recording rendering diagnostics in the session log. Applies at the next game start.";
constexpr char kAllowOverlayProgramsHelp[] =
    "For programs that draw over games (recording, chat, store and performance overlays). On, PLAY starts the game as a "
    "separate program from this launcher, so they can attach to it cleanly. Off starts the game the usual way.";

trg::Theme LauncherTheme() {
    trg::Theme theme = trg::Theme::Midnight().WithAccent(kAccent).WithAction(kAccent, kActionEdge, kActionLink);
    theme.bg = Rgb(0x0C, 0x15, 0x0F);
    theme.panel = Rgb(0x14, 0x22, 0x18);
    theme.frame = Rgb(0x21, 0x33, 0x25);
    theme.frame_hot = Rgb(0x2F, 0x46, 0x34);
    theme.frame_active = Rgb(0x39, 0x52, 0x3E);
    theme.popup = Rgb(0x1C, 0x2C, 0x20);
    theme.border_row = Rgb(0x32, 0x46, 0x37);
    theme.border_panel = Rgb(0x48, 0x65, 0x4D);
    theme.text = Rgb(0xF0, 0xF5, 0xED);
    theme.dim = Rgb(0xAC, 0xC0, 0xAC);
    theme.accent_hot = kActionHover;
    theme.action_hot = kActionHover;
    theme.action_active = kActionPressed;
    theme.good = Rgb(0x25, 0x54, 0x34);
    theme.good_dot = kActionLink;
    // Warnings stay red-orange so they are never mistaken for the accent.
    theme.warn = ImVec4(0.47f, 0.18f, 0.10f, 1.0f);
    theme.warn_dot = ImVec4(1.0f, 0.45f, 0.30f, 1.0f);
    return theme;
}

trg::HeaderPainter LauncherHeader(std::function<ImTextureID(int, int)> art, float art_aspect) {
    const trg::HeaderPainter gradient = trg::headers::Gradient(
        IM_COL32(13, 24, 16, 255), IM_COL32(25, 58, 38, 255), IM_COL32(14, 38, 23, 255), IM_COL32(6, 16, 12, 255));
    return [gradient, art = std::move(art), art_aspect](const trg::HeaderContext& c) {
        gradient(c);
        const HeaderArtRect rect = PlaceHeaderArt(c.min.y, c.max.x, c.max.y, art_aspect);
        const float framebuffer = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 1.0f);
        const ImTextureID texture = art(static_cast<int>((rect.max_x - rect.min_x) * framebuffer + 0.5f),
                                        static_cast<int>((rect.max_y - rect.min_y) * framebuffer + 0.5f));
        if (texture == ImTextureID{}) {
            return;
        }
        for (const HeaderArtStrip& strip : SplitHeaderArt(rect)) {
            c.draw->AddImage(ImTextureRef(texture), ImVec2(strip.min_x, rect.min_y), ImVec2(strip.max_x, rect.max_y),
                             ImVec2(strip.min_u, 0.0f), ImVec2(strip.max_u, 1.0f));
        }
    };
}

__attribute__((format(printf, 1, 2))) void Log(const char* format, ...) {
    std::printf("Launcher: ");
    va_list args;
    va_start(args, format);
    std::vprintf(format, args);
    va_end(args);
    std::printf("\n");
}

bool LoadLauncherImage(const char* file, AlnPng::Image& image) {
    const char* base = SDL_GetBasePath();
    if (!base) {
        return false;
    }
    const std::filesystem::path path = PathFromUtf8(base) / "assets" / "launcher" / file;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    const std::vector<unsigned char> encoded((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!AlnPng::DecodeRgba(encoded.data(), encoded.size(), image)) {
        Log("launcher image could not be decoded: %s", Utf8(path).c_str());
        return false;
    }
    return true;
}

const char* StatusTitle(GameFileState state) {
    switch (state) {
    case GameFileState::kValid: return Tr("Ready to play");
    case GameFileState::kMissing: return Tr("Game files needed");
    case GameFileState::kDifferentVersion: return Tr("Different version of Tearaway Unfolded");
    case GameFileState::kReadError: return Tr("Could not read the game files");
    }
    return "";
}

std::string StatusDetail(GameFileState state) {
    switch (state) {
    case GameFileState::kValid: return "";
    case GameFileState::kMissing: return Tr("Install the game from your own .pkg file.");
    case GameFileState::kDifferentVersion: return Tr("Install a supported build from your own .pkg file.");
    case GameFileState::kReadError: return Tr("Check that the game folder can be read, then install again.");
    }
    return "";
}

GameCheck CheckAndLog(const GamePaths& paths) {
    const GameCheck check = CheckGameFiles(paths, TearawayBuilds());
    Log("game files in %s: %s%s%s%s", Utf8(paths.app0).c_str(), StateName(check.state), check.detail.empty() ? "" : " (",
        check.detail.c_str(), check.detail.empty() ? "" : ")");
    if (check.build) {
        Log("build %s (%s)", check.build->label, check.build->content_id);
    }
    if (!check.eboot_sha256.empty()) {
        Log("eboot.bin SHA-256 %s", check.eboot_sha256.c_str());
    }
    return check;
}

std::filesystem::path SettingsPath(const AlnLauncherConfig& config) {
    if (config.settings_file && *config.settings_file) {
        return PathFromUtf8(config.settings_file);
    }
    return UserSettingsPath(PathFromUtf8(config.user_dir ? config.user_dir : "user"));
}

bool SeparateGameProcess(const AlnLauncherConfig& config, const LauncherSettings& settings) {
    return config.game_process && SeparateGameProcessWanted(settings.GetBool(kAllowOverlayProgramsKey, false));
}

// The saved settings are final here: the game process reads them from the same file, the session-only cheats from
// its arguments.
bool StartGameProcess(const AlnLauncherConfig& config, const LauncherSettings& settings, std::string& error) {
    Log("starting overlay-compatible game process");
    std::vector<std::string> arguments =
        GameProcessArguments(trg::update::CurrentProcessArguments(), config.log_file ? config.log_file : "");
    const std::vector<std::string> session = SessionCheatArguments(settings);
    arguments.insert(arguments.end(), session.begin(), session.end());
    if (!CreateGameProcess(trg::update::CurrentExecutablePath(), arguments, error)) {
        Log("could not start the game process: %s", error.c_str());
        return false;
    }
    return true;
}

enum class Outcome { kRunning, kPlay, kQuit };

class LauncherApp {
public:
    LauncherApp(const AlnLauncherConfig& config, LauncherSettings& settings, GamePaths paths, GameCheck check)
        : config_(config), settings_(settings), paths_(std::move(paths)), files_(check.state), build_(check.build),
          alias_(check.state == GameFileState::kValid ? check.alias : nullptr), eboot_sha256_(check.eboot_sha256) {}

    bool game_process_started() const { return game_process_started_; }
    const std::string& failure_text() const { return host_.FailureText(); }

    // Runs the launcher window until Play or Quit. False when no window could be opened; failure_text says why.
    bool Run(Outcome& outcome) {
        HostOptions options;
        options.title = kPortName;
        options.restore = ReadPlacement(settings_);
        options.renderer_option = config_.launcher_renderer;
        aln_startup_phase("launcher opening");
        if (!host_.Open(options)) {
            return false;
        }
        aln_startup_phase("launcher loading pages");
        aln::launcher::StartupSteps steps(SDL_GetTicks());
        displays_ = ListDisplays();
        steps.Done("displays", SDL_GetTicks());
        if (!FinishInterruptedRemovals(RootsOf(paths_))) {
            Log("an interrupted update removal could not be finished yet");
        }
        if (!FinishInterruptedInstalls(RootsOf(paths_))) {
            Log("an interrupted game installation could not be put back yet");
        }
        steps.Done("removals", SDL_GetTicks());
        placement_ = PlacementTracker(host_.Restored());
        fonts_ = trg::LoadSystemFonts(trg::layout::kTextBody);
        steps.Done("fonts", SDL_GetTicks());
        if (LoadLauncherImage("header-art.png", header_art_image_)) {
            header_art_aspect_ = float(header_art_image_.width) / float(header_art_image_.height);
        }
        steps.Done("images", SDL_GetTicks());
        dlc_page_ = std::make_unique<DlcPage>();
        RefreshDlc();
        steps.Done("dlc", SDL_GetTicks());
        trophy_page_ = std::make_unique<TrophyPage>(host_, UserDir());
        online_page_ = std::make_unique<OnlinePage>(UserDir());
        incident_page_ = std::make_unique<IncidentPage>(IncidentPlaces());
        if (UsesLegacyServices()) {
            net::OnlineConfig online = ReadOnlineConfig(settings_.file());
            net::apply_environment(online);
            incident_page_->CheckReports(online);
        }
        steps.Done("pages", SDL_GetTicks());
        trg::SetTranslator(&TranslateLauncherText);
#ifdef _WIN32
        ExecutableDirectory(dlss_directory_);
#endif
        launcher_ = std::make_unique<trg::Launcher>(MakeConfig());
        steps.Done("layout", SDL_GetTicks());
        if (RecompLauncherManagesUpdates()) {
            Log("updates: installed by RecompLauncher, the built-in updater is off");
        } else {
            auto updates = MakeUpdateConfig(InstallDir());
            if (!updates.releases_url.empty() || updates.release_json_override) {
                updater_ = std::make_unique<trg::update::UpdateController>(std::move(updates));
                updater_->StartCheck();
            }
        }
        steps.Done("updater", SDL_GetTicks());

        const uint64_t loaded_ms = SDL_GetTicks();
        Log("%s", steps.Line().c_str());
        aln_startup_phase("launcher first frame");
        outcome = Outcome::kRunning;
        host_.BeginFrame();
        outcome = Frame();
        host_.EndFrame(LauncherTheme().bg);
        aln_startup_phase("launcher showing");
        host_.Show();
        Log("shown, first frame in %llu ms", static_cast<unsigned long long>(SDL_GetTicks() - loaded_ms));
        aln_startup_phase("launcher running");
        if (host_.Request().software_recovery()) {
            StartGraphicsDetection(false);
        } else {
            Log("startup: vulkan probe pending");
        }

        const double shown_at = ImGui::GetTime();
        int frames_shown = 0;
        aln::launcher::InteractionTrace trace(SDL_GetTicks(), host_.Focused());
        host_.TraceInput(&trace);
        int shown_page = launcher_->page();
        bool released = false;
        while (outcome == Outcome::kRunning) {
            const uint64_t waiting = SDL_GetTicks();
            if (!host_.WaitForFrame()) {
                outcome = Outcome::kQuit;
                break;
            }
            const uint64_t building = SDL_GetTicks();
            const uint64_t events = std::min<uint64_t>(uint64_t(host_.LastEventsNs()) / 1000000, building - waiting);
            host_.BeginFrame();
            outcome = Frame();
            if (!released && ImGui::GetIO().MouseReleased[ImGuiMouseButton_Left]) {
                released = true;
                const ImVec2 mouse = ImGui::GetIO().MousePos;
                trace.Release(building, mouse.x, mouse.y, ImGui::IsAnyItemHovered(), play_.starting(),
                              ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
            }
            const uint64_t presenting = SDL_GetTicks();
            host_.EndFrame(LauncherTheme().bg);
            const uint64_t presented = SDL_GetTicks();
            if (launcher_->page() != shown_page) {
                shown_page = launcher_->page();
                LogTrace(trace.PageShown(presented, SidebarPageName(shown_page)));
            }
            if (cards_.state == GraphicsCards::State::kNotAsked && !graphics_detection_.Busy() &&
                GraphicsProbeDue(++frames_shown, ImGui::GetTime() - shown_at)) {
                StartGraphicsDetection(false);
            } else if (graphics_retry_ && !graphics_detection_.Busy()) {
                graphics_retry_ = false;
                StartGraphicsDetection(true);
            }
            if (std::optional<GraphicsCards> cards = graphics_detection_.Take()) {
                ShowGraphicsCards(std::move(*cards));
            }
            const uint64_t ended = SDL_GetTicks();
            LogTrace(trace.Frame(ended, {{"events", events},
                                         {"frame pacing", building - waiting - events},
                                         {"build", presenting - building},
                                         {"present", presented - presenting},
                                         {"after frame", ended - presented}}));
        }
        host_.TraceInput(nullptr);
        for (const std::string& line : trace.Close(SDL_GetTicks())) {
            LogTrace(line);
        }
        graphics_detection_.Wait();
        aln_startup_phase("launcher loop ended");
        if (!skip_finish_save_) {
            SavePlacement(placement_.Flush());
        }
        if (placement_.Current()) {
            host_.LogPlacement("close", *placement_.Current());
        }
        incident_page_->Poll();
        if (updater_) {
            updater_->Cancel();
            if (updater_->Busy()) {
                // Do not join a network call on the UI thread when the launcher leaves.
                updater_.release();
            }
        }
        launcher_.reset();
        dlc_page_.reset();
        trophy_page_.reset();
        online_page_.reset();
        host_.Close();
        Log(outcome == Outcome::kPlay ? "closed, starting the game" : "closed");
        return true;
    }

private:
    Outcome Frame() {
        TrackPlacement();
        incident_page_->Poll();
        PollInstall();
        std::string profile_error;
        const auto profile_state = profile_task_.Finish(&profile_error);
        if (profile_state != trg::Task::State::kIdle) {
            launcher_->SetStatus(profile_error.empty() ? Tr(profile_success_) : Tr(profile_error), 8.0);
        }
#ifdef _WIN32
        PollDlssInstall();
#endif
        PollUpdate();
        PollOnline();
        KeepCheatsOffOnline();
        NormalizeGraphicsCard();
        NormalizeGraphicsSettings();
        if (play_.starting() && ImGui::GetTime() - play_started_ >= kPlayFeedbackSeconds) {
            if (!SeparateGameProcess(config_, settings_)) {
                return Outcome::kPlay;
            }
            SavePlacement(placement_.Flush());
            std::string error;
            if (StartGameProcess(config_, settings_, error)) {
                skip_finish_save_ = true;
                game_process_started_ = true;
                return Outcome::kPlay;
            }
            play_.Cancel();
            launcher_->SetStatus(Tr("Could not start the game. ") + TrValue(error), 10.0);
        }
        ImGuiIO& io = ImGui::GetIO();
        if (play_.starting()) {
            io.ClearInputKeys();
            io.ClearInputMouse();
        }
        ImGui::BeginDisabled(play_.starting());
        const trg::Result result = launcher_->Frame();
        ImGui::EndDisabled();
        if (updater_ && result == trg::Result::kNone && !play_.starting()) {
            if (HandleUpdateAction(
                    trg::update::DrawUpdateBanner(updater_->snapshot(), launcher_->config().theme, fonts_))) {
                return Outcome::kQuit;
            }
        }
        if (const std::optional<std::filesystem::path> picked = browser_.Draw(fonts_.regular, fonts_.size, LauncherTheme())) {
            if (browsing_restore_) {
                RestoreSaveBackup(*picked);
            } else if (browsing_for_ == PackageKind::kAddon) {
                if (browsing_folder_) {
                    StartDlcFolderInstall(Utf8(*picked));
                } else {
                    StartDlcInstall(Utf8(*picked));
                }
            } else {
                StartInstall(Utf8(*picked), browsing_for_);
            }
        }
        if (!browser_.active()) browsing_restore_ = false;
        if (play_.starting()) {
            DrawStartingMessage();
        }
        problem_.Draw(fonts_, LauncherTheme());
        switch (result) {
        case trg::Result::kPlay:
            RequestPlay();
            break;
        case trg::Result::kQuit:
            if (!play_.starting() && LauncherQuitAllowed(ImGui::IsKeyPressed(ImGuiKey_Escape, false))) {
                return Outcome::kQuit;
            }
            break;
        case trg::Result::kNone:
            break;
        }
        return Outcome::kRunning;
    }

    std::filesystem::path InstallDir() const {
        const std::filesystem::path executable = trg::update::CurrentExecutablePath();
        return executable.has_parent_path() ? executable.parent_path() : std::filesystem::current_path();
    }

    void PollUpdate() {
        if (updater_) {
            updater_->Poll();
        }
    }

    bool InstallRunning() const {
#ifdef _WIN32
        if (dlss_install_.running()) return true;
#endif
        return install_.running();
    }

    bool HandleUpdateAction(trg::update::UpdateUiAction action) {
        switch (action) {
        case trg::update::UpdateUiAction::kDownload:
            updater_->StartDownload();
            break;
        case trg::update::UpdateUiAction::kRetry:
            if (updater_->RetryNeedsInstall()) {
                if (InstallRunning()) {
                    launcher_->SetStatus("Wait for the current install to finish.", 5.0);
                    break;
                }
                if (!launcher_->Save()) {
                    break;
                }
                SavePlacement(placement_.Flush());
                if (updater_->Retry()) {
                    skip_finish_save_ = true;
                    return true;
                }
            } else {
                updater_->Retry();
            }
            break;
        case trg::update::UpdateUiAction::kRestart:
            if (InstallRunning()) {
                launcher_->SetStatus("Wait for the current install to finish.", 5.0);
                break;
            }
            if (!launcher_->Save()) {
                break;
            }
            SavePlacement(placement_.Flush());
            if (updater_->BeginInstall()) {
                skip_finish_save_ = true;
                return true;
            }
            break;
        case trg::update::UpdateUiAction::kNone:
            break;
        }
        return false;
    }

    // PLAY saves the settings once here, then starts the transition. A failed save keeps the launcher open.
    void RequestPlay() {
        if (play_.starting()) {
            return;
        }
        if (profile_task_.running()) {
            launcher_->SetStatus("Wait for the profile operation to finish.", 6.0);
            return;
        }
        Recheck();
        if (files_ == GameFileState::kValid && !GraphicsUsable()) {
            return;
        }
        switch (play_.Request(InstallRunning(), files_ == GameFileState::kValid, [this] { return launcher_->Save(); })) {
        case PlayRequest::kStarting:
            play_started_ = ImGui::GetTime();
            launcher_->SetStatus("", 0.0);
            Log("settings saved, starting the game");
            break;
        case PlayRequest::kFilesNotReady:
            launcher_->SetStatus(std::string(StatusTitle(files_)) + Tr(". Install the game files first."), 6.0);
            break;
        case PlayRequest::kBusy:
            launcher_->SetStatus("Wait for the installation to finish.", 6.0);
            break;
        case PlayRequest::kSaveFailed:
            Log("could not save the settings");
            break;
        }
    }

    bool GraphicsUsable() {
        if (!config_.check_graphics) {
            return true;
        }
        char cause[320] = "", advice[320] = "";
        if (config_.check_graphics(cause, sizeof(cause), advice, sizeof(advice))) {
            return true;
        }
        problem_.Show(cause, advice);
        Log("this system cannot run the game, staying open");
        return false;
    }

    void Recheck() {
        const GameCheck check = CheckAndLog(paths_);
        files_ = check.state;
        build_ = check.build;
        alias_ = check.state == GameFileState::kValid ? check.alias : nullptr;
        eboot_sha256_ = check.eboot_sha256;
        installed_builds_ = InstalledBuilds(RootsOf(paths_), TearawayBuilds());
        RefreshDlc();
    }

    void RefreshDlc() {
        if (dlc_page_) {
            dlc_page_->Refresh(files_, build_, RootsOf(paths_));
        }
    }

    void NormalizeGraphicsSettings() {
        const auto saved = settings_.Get(kRenderResolutionKey, kNativeResolution);
        const auto& resolution = aln_resolutions[aln_resolution_index(saved.c_str())];
        if (saved != resolution.key || !RenderResolutionName(build_, resolution)) {
            settings_.Set(kRenderResolutionKey, kNativeResolution);
        }
        if (!SupportsAspectRatio(build_, SavedAspectRatio())) {
            settings_.Set(kAspectRatioKey, kDefaultAspectRatio);
        }
    }

    static void LogTrace(const std::string& line) {
        if (!line.empty()) {
            Log("%s", line.c_str());
        }
    }

    std::string SidebarPageName(int page) const {
        const std::vector<trg::Page>& pages = launcher_->config().pages;
        return page >= 0 && size_t(page) < pages.size() ? pages[size_t(page)].name : std::to_string(page);
    }

    // Until the result is taken, the Graphics card row says it is detecting. Nothing else in the launcher uses Vulkan,
    // and Play's own check shares the probe's lock.
    void StartGraphicsDetection(bool retry) {
        cards_ = GraphicsCards{};
        graphics_detection_.Start([skip = host_.Request().software_recovery(), retry, marker = UserDir() / kGpuProbeMarker] {
            const char* phase = aln_startup_phase_current();
            aln_startup_phase("launcher graphics card detection");
            GraphicsCards cards = DetectGraphicsCards(skip, retry, marker,
                                                      [] {
                                                          std::printf("Launcher: startup: vulkan probe starting\n");
                                                          std::fflush(stdout);
                                                      },
                                                      [] {
                                                          AlnGpuProbe probe;
                                                          aln_gpu_probe(&probe);
                                                          return probe;
                                                      });
            aln_startup_phase(phase);
            return cards;
        });
    }

    void ShowGraphicsCards(GraphicsCards cards) {
        cards_ = std::move(cards);
        gpu_names_ = cards_.names;
        switch (cards_.state) {
        case GraphicsCards::State::kSkipped: Log("startup: vulkan probe skipped, software recovery mode"); break;
        case GraphicsCards::State::kInterrupted:
            Log("startup: vulkan probe skipped, the last one did not finish (%s)", kGpuProbeMarker);
            break;
        case GraphicsCards::State::kProbed:
            Log("startup: vulkan probe %s, %zu usable card(s)", cards_.names.empty() ? "failed" : "completed",
                cards_.names.size());
            break;
        case GraphicsCards::State::kNotAsked: break;
        }
    }

    void NormalizeGraphicsCard() {
        const std::string current = settings_.Get(kGraphicsCardKey);
        const int found = AlnGraphics::ResolveGpuByName(gpu_names_, current);
        if (found >= 0 && gpu_names_[found] != current) {
            settings_.Set(kGraphicsCardKey, gpu_names_[found]);
        }
    }

    void TrackPlacement() {
        const auto state = host_.State();
        if (!state) {
            return;
        }
        placement_.Observe(*state, host_.Fullscreen(), ImGui::GetTime());
        SavePlacement(placement_.TakeSettled(ImGui::GetTime()));
    }

    void SavePlacement(const std::optional<WindowPlacement>& placement) {
        if (placement && !settings_.SaveNow(PlacementValues(*placement))) {
            Log("could not save the launcher window placement");
        }
    }

    void DrawStartingMessage() {
        const char* text = Tr("Settings saved. Starting game...");
        ImGui::PushFont(fonts_.semibold, fonts_.size * 1.5f);
        const float size = ImGui::GetFontSize();
        const ImVec2 text_size = ImGui::CalcTextSize(text);
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const ImVec2 pos(viewport->Pos.x + (viewport->Size.x - text_size.x) * 0.5f,
                         viewport->Pos.y + (viewport->Size.y - text_size.y) * 0.5f);
        ImGui::GetForegroundDrawList()->AddText(ImGui::GetFont(), size, pos, ImGui::GetColorU32(kAccent), text);
        ImGui::PopFont();
    }

    trg::LauncherConfig MakeConfig() {
        trg::LauncherConfig c;
        c.settings = &settings_;
        c.save_on_play = false;
        c.theme = LauncherTheme();
        c.hints = "Enter  Play     Alt+F4  Quit     Ctrl+S  Save";
        c.fonts = fonts_;
        c.branding.title = kPortName;
        c.branding.fade_into_page = false;
        c.branding.subtitle_color = kAccent;
        c.branding.subtitle_segments = {
            {"PC PORT   \xC2\xB7   ", ""},
            {"v" ALN_PORT_VERSION, ""},
        };
        c.branding.background = LauncherHeader([this](int width, int height) { return HeaderArtTexture(width, height); },
                                               header_art_aspect_);
        c.note = "Play applies the changes. Save keeps them without starting.";
        for (const PageId page : kPageOrder) {
            if (!UsesLegacyServices() &&
                (page == PageId::kOnline || page == PageId::kCheats || page == PageId::kBugReport)) {
                continue;
            }
            c.pages.push_back(MakePage(page));
            c.pages.back().icon = [this, page](int pixels) { return PageIconTexture(page, pixels); };
        }
        c.can_play = [this] {
            if (profile_task_.running()) {
                return trg::PlayCheck{false, "Wait for the profile operation to finish.", 0};
            }
            if (InstallRunning()) {
                return trg::PlayCheck{false, "Wait for the installation to finish.", 0};
            }
            if (files_ != GameFileState::kValid) {
                return trg::PlayCheck{false, "The game files are not ready: see the Play page.", 0};
            }
            if (UsesLegacyServices() && online_page_->PlayNeedsTest(settings_)) {
                if (play_attempts_.Pressed(ImGui::GetFrameCount())) online_page_->PointToConnectionTest();
                const auto online = std::find(std::begin(kPageOrder), std::end(kPageOrder), PageId::kOnline);
                return trg::PlayCheck{false, kConnectionTestRequired, static_cast<int>(online - std::begin(kPageOrder))};
            }
            return trg::PlayCheck{};
        };
        return c;
    }

    ImTextureID HeaderArtTexture(int width, int height) {
        if (width != header_art_width_ || height != header_art_height_) {
            header_art_width_ = width;
            header_art_height_ = height;
            host_.DestroyTexture(header_art_);
            const std::vector<uint8_t> rgba = ScaleArtRgba(header_art_image_.rgba.data(), header_art_image_.width,
                                                           header_art_image_.height, width, height);
            header_art_ = rgba.empty() ? ImTextureID{} : host_.CreateTexture(rgba.data(), width, height);
        }
        return header_art_;
    }

    ImTextureID PageIconTexture(PageId page, int pixels) {
        const auto [icon, is_new] = page_icons_.try_emplace({page, pixels});
        if (is_new) {
            const std::vector<uint8_t> rgba = RenderPageIcon(page, pixels);
            if (!rgba.empty()) {
                icon->second = host_.CreateTexture(rgba.data(), pixels, pixels);
            }
            if (icon->second == ImTextureID{}) {
                Log("sidebar icon unavailable: page %d at %d px", static_cast<int>(page), pixels);
            }
        }
        return icon->second;
    }

    trg::Page MakePage(PageId page) {
        const std::string name(PageName(page));
        switch (page) {
        case PageId::kPlay:
            return {name, "Check the game files and start playing.", [this](trg::Ui& ui) { PagePlay(ui); },
                    [this] { return files_ != GameFileState::kValid; }, nullptr};
        case PageId::kDlc:
            return {name, "Install and check add-on packages.", [this](trg::Ui& ui) { PageDlc(ui); }, nullptr, nullptr};
        case PageId::kDisplay:
            return {name, "Window, monitor and presentation.", [this](trg::Ui& ui) { PageDisplay(ui); },
                    nullptr, nullptr};
        case PageId::kGraphics:
            return {name, "Upscaling, anti-aliasing and texture filtering.", [this](trg::Ui& ui) { PageGraphics(ui); },
                    nullptr, nullptr};
        case PageId::kGameplay:
            return {name, "Frame rate, readouts and startup options.", [this](trg::Ui& ui) { PageGameplay(ui); },
                    nullptr, nullptr};
        case PageId::kCheats:
            return {name, cheats::kLauncherPageSubtitle, [this](trg::Ui& ui) { PageCheats(ui); }, nullptr, nullptr};
        case PageId::kControls:
            return {name, "Controller and keyboard.", [this](trg::Ui& ui) { PageControls(ui); }, nullptr, nullptr};
        case PageId::kOnline:
            return {name, "Online co-op over the Internet: connection status, friends, invitations and public rooms.",
                    [this](trg::Ui& ui) { PageOnline(ui); }, nullptr,
                    [this] { return online_page_ ? static_cast<int>(online_page_->PendingRequests()) : 0; }};
        case PageId::kTrophies:
            return {name, "Your trophies on this PC.", [this](trg::Ui& ui) { PageTrophies(ui); }, nullptr, nullptr};
        case PageId::kBugReport:
            return {name, "Report a problem and send it with one game log.", [this](trg::Ui& ui) { PageBugReport(ui); },
                    [this] { return incident_page_->HasReportUpdates(); }, nullptr};
        case PageId::kAbout:
            return {name, "This port, and where your files and settings live.", [this](trg::Ui& ui) { PageAbout(ui); },
                    nullptr, nullptr};
        }
        return {};
    }

    void PagePlay(trg::Ui& ui) {
        const bool ready = files_ == GameFileState::kValid;
        const std::string title =
            ready && build_ ? std::string(StatusTitle(files_)) + " \xC2\xB7 " + BuildDisplayName(*build_) : StatusTitle(files_);
        const std::string form = alias_ ? std::string(" \xC2\xB7 ") + Tr(alias_->name) : "";
        const std::string detail = ready && build_ ? BuildMetadataText(*build_, alias_) + form : StatusDetail(files_);
        ui.StatusCard(ready ? trg::Status::kReady : trg::Status::kAttention, title.c_str(), detail.c_str());
        if (!install_failure_.empty()) {
            ui.Spacer(4);
            ImGui::PushStyleColor(ImGuiCol_Text, ui.theme().warn_dot);
            ImGui::TextUnformatted(Tr(install_failure_.c_str()));
            ImGui::PopStyleColor();
            ui.Help(install_failure_text_.c_str());
            ui.Spacer(4);
        }
        if (ready && UsesLegacyServices() && online_page_->PlayNeedsTest(settings_)) {
            ui.Spacer(4);
            ImGui::PushStyleColor(ImGuiCol_Text, ui.theme().warn_dot);
            ImGui::TextWrapped("%s", Tr(kConnectionTestRequired));
            ImGui::PopStyleColor();
            ui.Spacer(4);
        }
        ui.Row("Game files");
        if (!ui.TaskProgress(install_)) {
            const bool clicked = ready ? ImGui::Button(Tr("Reinstall game..."), ImVec2(-FLT_MIN, 0))
                                       : ui.AccentButton("Install game...");
            InstallSourceMenu(clicked);
        }
        ui.EndRows();
        ui.Help(GameFilesHelp().c_str());
        if (ready && UsesLegacyServices()) {
            ui.Row("Update", kUpdateHelp);
            ImGui::BeginDisabled(install_.running());
            if (ImGui::Button(Tr("Install update..."), ImVec2(-FLT_MIN, 0))) {
                BrowseAndInstall(PackageKind::kUpdate);
            }
            ImGui::EndDisabled();
            if (!replace_source_.empty() && !install_.running()) {
                const std::string question =
                    std::string(Tr("Replace the complete package with this update?")) + "\n\n" +
                    Tr("The complete package folder is replaced by the base game with this update laid over it, so "
                       "the update can be removed later. The complete package stays in place until the new "
                       "installation is ready and checked.") +
                    "\n" + Tr("Saves, settings and DLC are kept.");
                if (ui.ConfirmRow("Complete package",
                                  "This version is installed from a complete package. It can be replaced by the base "
                                  "game with this update laid over it.",
                                  "Replace with update...", question.c_str(), "Replace")) {
                    StartInstall(replace_source_, PackageKind::kUpdate, true);
                }
            }
            if (build_ && !InstalledUpdatesOf(RootsOf(paths_), build_->title_id).empty()) {
                const std::string question = std::string(Tr("Remove installed updates?")) + "\n\n" +
                                             Tr("This removes installed game updates for ") + build_->title_id +
                                             Tr(" and returns the game to its base version.") + "\n" +
                                             Tr("The base game and save data will not be removed.");
                if (ui.ConfirmRow("Remove update", "Returns to the base game; saves are kept.", "Remove Update...",
                                  question.c_str(), "Remove Update")) {
                    RemoveUpdates();
                }
            }
            ui.EndRows();
        }
        InstalledVersionRows(ui);
        ui.Toggle("Show this launcher", kShowLauncherHelp, kShowLauncherKey, true, "Off", "On");
        ui.EndRows();
    }

    // The desktop's chooser (Windows' own, zenity or kdialog) unless there is none or ALN_FILE_CHOOSER=builtin.
    static bool UseBuiltInChooser() {
#ifdef _WIN32
        return false;
#else
        const std::string_view preference = FileChooserPreference();
        if (preference != "") {
            return preference == "builtin";
        }
        return std::system("command -v zenity >/dev/null 2>&1 || command -v kdialog >/dev/null 2>&1") != 0;
#endif
    }

    void InstallSourceMenu(bool open) {
        constexpr char kPopup[] = "install_source";
        const ImVec2 button_min = ImGui::GetItemRectMin(), button_max = ImGui::GetItemRectMax();
        if (open) {
            ImGui::OpenPopup(kPopup);
        }
        ImGui::SetNextWindowPos(ImVec2(button_min.x, button_max.y + 4.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSizeConstraints(ImVec2(button_max.x - button_min.x, 0.0f), ImVec2(FLT_MAX, FLT_MAX));
        if (!ImGui::BeginPopup(kPopup)) {
            return;
        }
        std::optional<InstallSource> chosen;
        for (const InstallSource source : {InstallSource::kPackage, InstallSource::kFolder}) {
            if (ImGui::Selectable(InstallSourceLabel(source))) {
                chosen = source;
            }
            if (source == InstallSource::kPackage) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndPopup();
        if (chosen) {
            BrowseAndInstall(PackageKind::kBase, *chosen);
        }
    }

    void RemoveUpdates() {
        if (install_.running() || !build_) {
            return;
        }
        if (OtherProcessRunning(trg::update::CurrentExecutablePath())) {
            launcher_->SetStatus(Tr("Close the game before removing installed updates"), 6.0);
            return;
        }
        const std::string title_id = build_->title_id;
        const RemoveAllResult removed = RemoveInstalledUpdatesOf(RootsOf(paths_), title_id);
        Log("remove updates of %s: %zu removed, %zu failed%s%s", title_id.c_str(), removed.removed, removed.failed,
            removed.detail.empty() ? "" : ": ", removed.detail.c_str());
        paths_ = ActiveBuildPaths(RootsOf(paths_), TearawayBuilds());
        Recheck();
        if (trophy_page_) {
            trophy_page_->Invalidate();
        }
        if (build_) {
            Log("active game build: %s (%s)", build_->label, BuildMetadataText(*build_, alias_).c_str());
        }
        if (removed.base_missing) {
            launcher_->SetStatus(Tr("The base game is not ready, so the update was kept. Install the base game with "
                                    "Reinstall game first."),
                                 8.0);
            return;
        }
        launcher_->SetStatus(removed.ok() ? Tr("Installed updates removed")
                                          : Tr("Some installed updates could not be removed. Close anything using the "
                                               "game files and try again."),
                             removed.ok() ? 6.0 : 8.0);
    }

    static const char* ProvenanceText(InstallProvenance provenance) {
        switch (provenance) {
        case InstallProvenance::kBasePackage: return "Base game.";
        case InstallProvenance::kUpdateLayers: return "Update laid over the base game. It can be removed.";
        case InstallProvenance::kCompletePackage:
            return "Complete package: the base game and the update in one. There is no separate update to remove.";
        case InstallProvenance::kNone: break;
        }
        return "";
    }

    // Every installed version with where it came from; a ready one that is not active can be made active without
    // copying anything.
    void InstalledVersionRows(trg::Ui& ui) {
        const InstalledBuild* active = nullptr;
        for (const InstalledBuild& entry : installed_builds_) {
            std::string help = Tr(ProvenanceText(entry.provenance));
            if (!entry.has_image) {
                help += std::string(" ") + Tr("Not ready: install it again.");
            }
            const std::string name = BuildDisplayName(*entry.build);
            ui.Row(name.c_str(), help.c_str());
            ImGui::PushID(entry.build->folder);
            if (entry.active) {
                active = &entry;
                ImGui::TextUnformatted(Tr("Active version"));
            } else {
                ImGui::BeginDisabled(install_.running() || !entry.has_image);
                if (ImGui::Button(Tr("Switch to this version"), ImVec2(-FLT_MIN, 0))) {
                    SwitchToBuild(*entry.build);
                }
                ImGui::EndDisabled();
            }
            ImGui::PopID();
        }
        if (active && active->provenance == InstallProvenance::kCompletePackage && !BaseInstalledFor(active->build) &&
            BaseBuildOf(*active->build)) {
            ui.Row("Base game");
            ImGui::TextWrapped("%s", Tr("To play the base game again, install its base package with Reinstall game. "
                                        "The complete package stays installed."));
        }
        ui.EndRows();
    }

    void PageDlc(trg::Ui& ui) {
        if (!dlc_page_) {
            return;
        }
        std::string active_item;
        {
            std::lock_guard<std::mutex> guard(dlc_progress_mutex_);
            active_item = dlc_active_item_;
        }
        dlc_page_->Draw(ui, install_, active_item, BuildPinned(),
                        {[this] { BrowseAndInstallDlc(); }, [this] { BrowseAndInstallDlcFolder(); },
                         [this](const std::string& label) { RemoveSingleDlc(label); },
                         [this] { RemoveAllDlc(); }});
    }

    bool DlcRemovalAllowed() {
        if (install_.running() || BuildPinned()) {
            return false;
        }
        if (OtherProcessRunning(trg::update::CurrentExecutablePath())) {
            Log("DLC: removal blocked while game is running");
            if (dlc_page_) {
                dlc_page_->SetFeedback({Tr("Close the game before removing DLC."), true});
            }
            return false;
        }
        return true;
    }

    AddonRemoveOptions CurrentDlcRemoveOptions() const {
        AddonRemoveOptions options;
        options.scrub_facts = GatherPrivateFacts({InstallDir(), UserDir().parent_path()}, UserDir());
        options.game_running = OtherProcessRunning(trg::update::CurrentExecutablePath());
        return options;
    }

    void RemoveSingleDlc(const std::string& label) {
        if (!build_ || !DlcRemovalAllowed()) {
            return;
        }
        const AddonRemoveResult removed = RemoveAddon(RootsOf(paths_), build_->title_id, label, CurrentDlcRemoveOptions());
        RefreshDlc();
        const std::string name = removed.display_name.empty() ? label : removed.display_name;
        if (removed.ok()) {
            Log("DLC: removed %s", name.c_str());
        } else {
            Log("DLC: could not remove %s: %s", name.c_str(), removed.detail.c_str());
        }
        if (dlc_page_) {
            dlc_page_->SetFeedback(FormatDlcRemoveFeedback(removed));
        }
    }

    void RemoveAllDlc() {
        if (!build_ || !DlcRemovalAllowed()) {
            return;
        }
        const AddonRemoveAllResult removed = RemoveAllAddons(RootsOf(paths_), build_->title_id, CurrentDlcRemoveOptions());
        RefreshDlc();
        for (const std::string& line : removed.log_lines) {
            Log("%s", line.c_str());
        }
        Log("DLC: remove all finished (removed=%zu, failed=%zu)", removed.removed, removed.failed);
        if (dlc_page_) {
            dlc_page_->SetFeedback(FormatDlcRemoveAllFeedback(removed));
        }
    }

    bool DlcInstallAllowed() {
        if (files_ != GameFileState::kValid || !build_) {
            if (dlc_page_) {
                dlc_page_->SetFeedback({Tr("Install a supported game first."), true});
            }
            return false;
        }
        if (!BuildSupportsDlc(build_->title_id, build_->version)) {
            if (dlc_page_) {
                dlc_page_->SetFeedback({Tr(std::string_view(build_->title_id) == kDlcTitleId
                                               ? "DLC requires game update 1.06."
                                               : "DLC requires CUSA00062 1.06."),
                                        true});
            }
            return false;
        }
        if (OtherProcessRunning(trg::update::CurrentExecutablePath())) {
            if (dlc_page_) {
                dlc_page_->SetFeedback({Tr("Close the game before installing DLC."), true});
            }
            return false;
        }
        return true;
    }

    ActiveGameContext CurrentDlcContext() const {
        const PrivateFacts facts = GatherPrivateFacts({InstallDir(), UserDir().parent_path()}, UserDir());
        return ActiveGameContext::FromBuild(build_, eboot_sha256_, facts);
    }

    void BrowseAndInstallDlc() {
        if (install_.running() || browser_.active() || BuildPinned() || !DlcInstallAllowed()) {
            return;
        }
        if (UseBuiltInChooser()) {
            browsing_for_ = PackageKind::kAddon;
            browsing_folder_ = false;
            browser_.Open(paths_.app0.parent_path().parent_path().parent_path());
            return;
        }
        StartDlcInstall(trg::BrowseForFile(Tr(kInstallDlcTitle), {{Tr("PS4 packages (*.pkg)"), "*.pkg;*.PKG"}}));
    }

    void BrowseAndInstallDlcFolder() {
        if (install_.running() || browser_.active() || BuildPinned() || !DlcInstallAllowed()) {
            return;
        }
        if (UseBuiltInChooser()) {
            browsing_for_ = PackageKind::kAddon;
            browsing_folder_ = true;
            browser_.Open(paths_.app0.parent_path().parent_path().parent_path(), InstallSource::kFolder,
                          kInstallDlcFolderTitle, "Select the folder with your DLC packages or extracted add-ons.");
            return;
        }
        StartDlcFolderInstall(trg::BrowseForFolder(Tr(kInstallDlcFolderTitle)));
    }

    void StartDlcInstall(const std::string& picked) {
        if (picked.empty() || BuildPinned() || !DlcInstallAllowed()) {
            return;
        }
        if (dlc_page_) {
            dlc_page_->ClearFeedback();
        }
        {
            std::lock_guard<std::mutex> guard(dlc_progress_mutex_);
            dlc_active_item_.clear();
        }
        install_job_ = InstallJobKind::kDlcSingle;
        outcome_ = std::make_shared<InstallResult>();
        const std::filesystem::path source = PathFromUtf8(picked);
        const bool started = install_.Start(
            "Checking DLC package...",
            [outcome = outcome_, source, roots = RootsOf(paths_), title = std::string(build_->title_id),
             context = CurrentDlcContext()](trg::Task& task) {
                InstallHooks hooks;
                hooks.phase = [&task](const char* text) {
                    task.SetLabel(text);
                    task.Progress(0, 0);
                };
                hooks.progress = [&task](uint64_t done, uint64_t total) {
                    task.Progress(static_cast<long long>(done), static_cast<long long>(total));
                    return !task.cancelled();
                };
                *outcome = InstallAddon(source, roots, title, hooks, context, "single package");
                return outcome->ok() ? std::string() : DescribeAddonInstall(*outcome).title;
            });
        if (started) {
            Log("DLC: checking %s", Utf8(source.filename()).c_str());
        }
    }

    void StartDlcFolderInstall(const std::string& picked) {
        if (picked.empty() || BuildPinned() || !DlcInstallAllowed()) {
            return;
        }
        if (dlc_page_) {
            dlc_page_->ClearFeedback();
        }
        {
            std::lock_guard<std::mutex> guard(dlc_progress_mutex_);
            dlc_active_item_.clear();
        }
        install_job_ = InstallJobKind::kDlcFolder;
        dlc_batch_outcome_ = std::make_shared<DlcBatchResult>();
        const std::filesystem::path folder = PathFromUtf8(picked);
        const bool started = install_.Start(
            "Scanning DLC folder...",
            [this, batch = dlc_batch_outcome_, folder, roots = RootsOf(paths_), title = std::string(build_->title_id),
             context = CurrentDlcContext()](trg::Task& task) {
                DlcBatchHooks hooks;
                hooks.on_item = [this, &task](size_t index, size_t total, const std::string& item_name) {
                    task.SetLabel("Installing DLC " + std::to_string(index) + " of " + std::to_string(total));
                    task.Progress(0, 0);
                    std::lock_guard<std::mutex> guard(dlc_progress_mutex_);
                    dlc_active_item_ = item_name;
                };
                hooks.progress = [&task](uint64_t done, uint64_t total) {
                    task.Progress(static_cast<long long>(done), static_cast<long long>(total));
                    return !task.cancelled();
                };
                hooks.is_cancelled = [&task] { return task.cancelled(); };
                *batch = InstallAddonsFromFolder(folder, roots, title, hooks, context);
                return std::string();
            });
        if (started) {
            Log("DLC: scanning folder for packages");
        }
    }

    void BrowseAndInstall(PackageKind kind, InstallSource source = InstallSource::kPackage) {
        if (install_.running() || browser_.active() || BuildPinned()) {
            return;
        }
        if (UseBuiltInChooser()) {
            browsing_for_ = kind;
            browsing_folder_ = source == InstallSource::kFolder;
            browser_.Open(paths_.app0.parent_path().parent_path().parent_path(), source);
            return;
        }
        if (kind == PackageKind::kUpdate) {
            StartInstall(trg::BrowseForFile(Tr(kInstallUpdateTitle), {{Tr("PS4 packages (*.pkg)"), "*.pkg;*.PKG"}}), kind);
            return;
        }
        SourceChoosers choosers;
        choosers.file = [](const std::string& title, const std::vector<trg::FileFilter>& filters) {
            return trg::BrowseForFile(title, filters);
        };
        choosers.folder = [](const std::string& title) { return trg::BrowseForFolder(title); };
        StartInstall(ChooseInstallSource(source, choosers), kind);
    }

    // A test instance keeps its ALN_GAME_BUILD: installing or activating another build would move the active build
    // of every other instance.
    bool BuildPinned() const {
        const char* pinned = std::getenv(kPinnedBuildVariable);
        if (!pinned || !*pinned) {
            return false;
        }
        Log("game build pinned by %s=%s: package selection is off", kPinnedBuildVariable, pinned);
        return true;
    }

    void StartInstall(const std::string& picked, PackageKind kind, bool replace_complete_package = false) {
        if (picked.empty() || BuildPinned()) {
            return;
        }
        install_failure_.clear();
        install_failure_text_.clear();
        replace_source_.clear();
        install_source_ = picked;
        install_kind_ = kind;
        install_job_ = InstallJobKind::kGame;
        outcome_ = std::make_shared<InstallResult>();
        const bool started = install_.Start(
            kInstallStartLabel,
            [outcome = outcome_, source = PathFromUtf8(picked), roots = RootsOf(paths_),
             replace = files_ == GameFileState::kValid, kind, replace_complete_package](trg::Task& task) {
                InstallHooks hooks;
                hooks.replace_active = replace;
                hooks.replace_complete_package = replace_complete_package;
                hooks.expected = kind;
                hooks.phase = [&task](const char* text) {
                    task.SetLabel(text);
                    task.Progress(0, 0);
                };
                hooks.progress = [&task](uint64_t done, uint64_t total) {
                    task.Progress(static_cast<long long>(done), static_cast<long long>(total));
                    return !task.cancelled();
                };
                *outcome = InstallGame(source, roots, hooks, TearawayBuilds());
                return outcome->ok() ? std::string() : std::string(DescribeInstall(*outcome).title);
            });
        if (started) {
            Log("%s from %s%s", kind == PackageKind::kUpdate ? "installing an update" : "installing the game",
                picked.c_str(), replace_complete_package ? ", replacing the installed complete package" : "");
        }
    }

    void SwitchToBuild(const GameBuild& build) {
        if (install_.running() || BuildPinned()) {
            return;
        }
        if (OtherProcessRunning(trg::update::CurrentExecutablePath())) {
            launcher_->SetStatus(Tr("Close the game before switching the game version"), 6.0);
            return;
        }
        install_failure_.clear();
        install_failure_text_.clear();
        replace_source_.clear();
        install_source_.clear();
        install_job_ = InstallJobKind::kGame;
        outcome_ = std::make_shared<InstallResult>();
        const bool started = install_.Start(
            "Checking the installed version...", [outcome = outcome_, roots = RootsOf(paths_), target = &build](trg::Task&) {
                *outcome = ActivateInstalledBuild(roots, *target);
                return outcome->ok() ? std::string() : std::string(DescribeInstall(*outcome).title);
            });
        if (started) {
            Log("switching the active game to %s", build.label);
        }
    }

    // Whether the base an update is laid over is installed, so replacing a complete package can succeed.
    bool BaseInstalledFor(const GameBuild* build) const {
        const GameBuild* base = build ? BaseBuildOf(*build) : nullptr;
        return base && std::any_of(installed_builds_.begin(), installed_builds_.end(),
                                   [&](const InstalledBuild& entry) { return entry.build == base && entry.has_image; });
    }

    // Runs every frame so a finished install is picked up whichever page is open.
    void PollInstall() {
        if (install_.Finish() == trg::Task::State::kIdle) {
            return;
        }
        {
            std::lock_guard<std::mutex> guard(dlc_progress_mutex_);
            dlc_active_item_.clear();
        }
        if (install_job_ == InstallJobKind::kDlcSingle) {
            const std::shared_ptr<InstallResult> outcome = std::move(outcome_);
            RefreshDlc();
            if (!outcome) {
                return;
            }
            if (!outcome->recognition.empty()) {
                Log("%s", outcome->recognition.c_str());
            }
            if (outcome->status == InstallStatus::kCancelled) {
                Log("DLC: installation cancelled");
            } else if (!outcome->ok()) {
                for (const std::string& line : outcome->diagnostics) {
                    std::printf("%s\n", line.c_str());
                }
                Log("DLC: installation rejected (%s)", outcome->detail.c_str());
            }
            if (dlc_page_) {
                dlc_page_->SetFeedback(FormatDlcSingleFeedback(*outcome));
            }
            return;
        }
        if (install_job_ == InstallJobKind::kDlcFolder) {
            const std::shared_ptr<DlcBatchResult> batch = std::move(dlc_batch_outcome_);
            RefreshDlc();
            if (!batch) {
                return;
            }
            for (const std::string& line : batch->log_lines) {
                Log("%s", line.c_str());
            }
            for (const std::vector<std::string>& block : batch->diagnostics) {
                for (const std::string& line : block) {
                    std::printf("%s\n", line.c_str());
                }
            }
            if (batch->total > 0) {
                Log("DLC: folder batch finished (installed=%zu, already_installed=%zu, unknown=%zu, failed=%zu%s)",
                    batch->installed, batch->already_installed, batch->unknown, batch->failed,
                    batch->cancelled ? ", cancelled" : "");
            }
            if (dlc_page_) {
                dlc_page_->SetFeedback(FormatDlcBatchFeedback(*batch));
            }
            return;
        }
        const std::shared_ptr<InstallResult> outcome = std::move(outcome_);
        if (!outcome) {
            return;
        }
        const InstallMessage message = DescribeInstall(*outcome);
        if (!outcome->recognition.empty()) {
            Log("%s", outcome->recognition.c_str());
        }
        const bool complete_package_in_the_way = outcome->status == InstallStatus::kActivated ||
                                                 outcome->status == InstallStatus::kAlreadyContainsUpdate ||
                                                 outcome->status == InstallStatus::kCompletePackageNeedsReplace;
        if (install_kind_ == PackageKind::kUpdate && !install_source_.empty() && outcome->installed_complete_package &&
            complete_package_in_the_way && BaseInstalledFor(outcome->build)) {
            replace_source_ = install_source_;
            Log("installed complete package of %s kept; it can be replaced by the update laid over the base",
                outcome->build->label);
        }
        if (outcome->ok()) {
            if (outcome->status == InstallStatus::kUpToDate) {
                Log("game already up to date: %s", outcome->detail.c_str());
            } else if (outcome->status == InstallStatus::kActivated) {
                Log("game activated: %s", outcome->build->label);
            } else {
                Log("game installed: %zu files (%zu linked), %llu bytes", outcome->files, outcome->linked,
                    static_cast<unsigned long long>(outcome->bytes));
            }
            paths_ = ActiveBuildPaths(RootsOf(paths_), TearawayBuilds());
            Recheck();
            if (trophy_page_) {
                trophy_page_->Invalidate();
            }
            std::string status = std::string(message.title) + ". " + message.text;
            if (build_ && files_ == GameFileState::kValid) {
                Log("active game build: %s (%s)", build_->label, BuildMetadataText(*build_, alias_).c_str());
                status += std::string(" ") + Tr("Installed version: ") + BuildDisplayName(*build_) + ".";
            }
            launcher_->SetStatus(status, 6.0);
            return;
        }
        if (outcome->status == InstallStatus::kCancelled) {
            Log("game install cancelled");
            launcher_->SetStatus(std::string(message.title) + ". " + message.text, 6.0);
            return;
        }
        for (const std::string& line : outcome->diagnostics) {
            std::printf("%s\n", line.c_str());
        }
        Log("game install failed: %s (%s)", message.title.c_str(), outcome->detail.c_str());
        // Bug Report reads this session's log from disk: the block must be there, whole, before the page opens.
        std::fflush(stdout);
        install_failure_ = message.title;
        install_failure_text_ = message.text;
        launcher_->SetStatus(Tr("Install failed: ") + install_failure_, 8.0);
    }

    void PageDisplay(trg::Ui& ui) {
        ui.Choice("Display mode", "Borderless Fullscreen fills the monitor. F11 switches while playing.", kDisplayModeKey,
                  "windowed", {{"windowed", "Windowed"}, {"borderless", "Borderless Fullscreen"}}, 2);
        const AlnAspectRatio& previous_aspect = SavedAspectRatio();
        ui.Row("Window size", kWindowSizeHelp);
        WindowSizeCombo();
        ui.Row("Monitor", kMonitorHelp);
        MonitorCombo();
        std::vector<trg::Option> aspects;
        for (const AlnAspectRatio& aspect : aln_aspect_ratios) {
            if (SupportsAspectRatio(build_, aspect)) {
                const bool experimental = (!build_ || build_->tearaway_display) &&
                                          std::string_view(aspect.key) == "21:9";
                aspects.push_back({aspect.key, experimental ? "21:9 Ultrawide (Experimental)" : aspect.name});
            }
        }
        if (aspects.size() > 1) {
            ui.Combo("Aspect Ratio", kAspectRatioHelp, kAspectRatioKey, kDefaultAspectRatio, aspects);
        }
        if (&SavedAspectRatio() != &previous_aspect) {
            const int height = settings_.GetInt(kWindowHeightKey, kDefaultWindowHeight);
            settings_.SetInt(kWindowWidthKey, WindowSizeOf(height, SavedAspectRatio()).width);
        }
        ui.Row("Graphics card", kGraphicsCardHelp);
        GraphicsCardCombo();
        ui.Toggle("VSync", kVSyncHelp, kVSyncKey, true, "Off", "On");
        std::vector<trg::Option> presentations;
        for (const PresentationChoice& choice : kPresentationChoices) {
            presentations.push_back({std::string(choice.key), std::string(choice.name)});
        }
        ui.Choice("Presentation", kPresentationHelp, kPresentationKey, kDefaultPresentation, presentations, 2);
        ui.EndRows();
    }

    const AlnAspectRatio& SavedAspectRatio() const {
        return aln_aspect_ratios[aln_aspect_index(settings_.Get(kAspectRatioKey, kDefaultAspectRatio).c_str())];
    }

    void WindowSizeCombo() {
        int width = settings_.GetInt(kWindowWidthKey, kDefaultWindowWidth);
        int height = settings_.GetInt(kWindowHeightKey, kDefaultWindowHeight);
        if (width <= 0 || height <= 0) {
            width = kDefaultWindowWidth;
            height = kDefaultWindowHeight;
        }
        const WindowSize current{width, height};
        if (ImGui::BeginCombo("##window_size", WindowSizeLabel(current).c_str())) {
            for (const WindowSize size : WindowSizesFor(SavedAspectRatio())) {
                const bool selected = size == current;
                if (ImGui::Selectable(WindowSizeLabel(size).c_str(), selected) && !selected) {
                    settings_.SetInt(kWindowWidthKey, size.width);
                    settings_.SetInt(kWindowHeightKey, size.height);
                }
            }
            ImGui::EndCombo();
        }
    }

    void GraphicsCardCombo() {
        const std::string current = settings_.Get(kGraphicsCardKey);
        if (gpu_names_.empty() && cards_.state == GraphicsCards::State::kNotAsked && !current.empty()) {
            ImGui::BeginDisabled();
            if (ImGui::BeginCombo("##graphics_card", current.c_str())) {
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
            return;
        }
        if (gpu_names_.empty()) {
            ImGui::TextUnformatted(Tr(GraphicsCardsProblem(cards_)));
            if (cards_.state == GraphicsCards::State::kInterrupted) {
                ImGui::SameLine();
                if (ImGui::SmallButton(Tr("Detect again"))) {
                    graphics_retry_ = true;
                }
            }
            return;
        }
        if (ImGui::BeginCombo("##graphics_card", current.c_str())) {
            for (const std::string& name : gpu_names_) {
                if (ImGui::Selectable(name.c_str(), name == current) && name != current) {
                    settings_.Set(kGraphicsCardKey, name);
                }
            }
            ImGui::EndCombo();
        }
    }

    void MonitorCombo() {
        const int current = settings_.GetInt(kMonitorKey, 1);
        if (ImGui::BeginCombo("##monitor", MonitorLabel(current, displays_).c_str())) {
            for (int i = 1; i <= static_cast<int>(displays_.size()); ++i) {
                if (ImGui::Selectable(MonitorLabel(i, displays_).c_str(), i == current) && i != current) {
                    settings_.SetInt(kMonitorKey, i);
                }
            }
            ImGui::EndCombo();
        }
    }

#ifdef _WIN32
    void PollDlssInstall() {
        std::string error;
        const auto result = dlss_install_.Finish(&error);
        if (result == trg::Task::State::kDone) {
            launcher_->SetStatus(Tr("NVIDIA DLSS runtime installed."), 8.0);
        } else if (result == trg::Task::State::kCancelled) {
            launcher_->SetStatus(Tr("DLSS installation cancelled."), 8.0);
        } else if (result == trg::Task::State::kFailed) {
            launcher_->SetStatus(Tr(error), 10.0);
        }
    }

    void DlssInstallRow(trg::Ui& ui) {
        if (dlss_directory_.empty()) {
            ui.Info("DLSS runtime", "Could not find the game executable folder.");
            return;
        }
        std::error_code ec;
        const bool has_runtime = std::filesystem::is_regular_file(dlss_directory_ / kDlssRuntimeName, ec);
        const bool has_bridge = std::filesystem::is_regular_file(dlss_directory_ / kDlssBridgeName, ec);
        const char* help = nullptr;
        if (!has_bridge) {
            help = has_runtime ? "DLSS needs tearaway_dlss.dll from the Windows ZIP or a local build."
                               : "Downloads 59 MB from NVIDIA. DLSS also needs the Tearaway bridge.";
        } else if (!has_runtime) {
            help = "Downloads 59 MB from NVIDIA.";
        }
        ui.RowLeft("DLSS runtime", help);
        ui.Link("NVIDIA DLSS license", kDlssLicenseUrl);
        ui.RowControl();
        if (dlss_install_.running()) {
            const float progress = dlss_install_.fraction();
            const bool cancelling = dlss_install_.cancelled();
            const std::string label = cancelling ? "Cancelling..." : dlss_install_.label();
            const float width = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x - 75 * ui.scale();
            ImGui::ProgressBar(progress >= 0.0f ? progress : -static_cast<float>(ImGui::GetTime()),
                               ImVec2(std::max(width, 1.0f), 0),
                               progress >= 0.0f && !cancelling ? nullptr : Tr(label.c_str()));
            ImGui::SameLine();
            ImGui::BeginDisabled(cancelling);
            if (ImGui::Button(Tr("Cancel"), ImVec2(-FLT_MIN, 0))) dlss_install_.Cancel();
            ImGui::EndDisabled();
        } else if (has_runtime) {
            ImGui::TextUnformatted(Tr("Runtime file present"));
        } else if (ui.AccentButton("Install DLSS")) {
            dlss_install_.Start("Downloading from NVIDIA...", [directory = dlss_directory_](trg::Task& task) {
                return InstallDlssRuntime(directory, task);
            });
        }
    }
#endif

    void PageGraphics(trg::Ui& ui) {
        std::vector<trg::Option> resolutions;
        const AlnAspectRatio& aspect = SavedAspectRatio();
        for (const AlnResolution& resolution : aln_resolutions) {
            if (const char* name = RenderResolutionName(build_, resolution)) {
                AlnResolution target = !build_ || build_->tearaway_display
                    ? aln_tearaway_render_target(&resolution, &aspect) : aln_render_target(&resolution, &aspect);
                target.name = name;
                resolutions.push_back({resolution.key, ResolutionLabel(target)});
            }
        }
        ui.Combo("Render resolution", AlnGraphics::RenderResolutionHelp, kRenderResolutionKey, kNativeResolution, resolutions);
#ifdef _WIN32
        const bool offer_dlss = build_ && build_->scene_scale;
#else
        constexpr bool offer_dlss = false;
#endif
        std::vector<trg::Option> upscalers;
        for (const auto& choice : AlnGraphics::UpscalerChoices(offer_dlss)) {
            upscalers.push_back({choice.key, choice.MenuLabel()});
        }
        ui.Combo("Upscaling", kUpscaleHelp, kUpscaleKey, "off", upscalers);
#ifdef _WIN32
        DlssInstallRow(ui);
#endif
        const bool dlss_selected = AlnGraphics::IsDlss(AlnGraphics::ParseUpscaler(settings_.Get(kUpscaleKey, "off")));
        if (build_ && build_->scene_scale) {
            if (dlss_selected) {
                ui.Row("Render scale", "The selected DLSS mode sets the scene resolution automatically.");
                ImGui::TextUnformatted(Tr("Automatic"));
            } else {
                std::vector<trg::Option> options;
                for (const int percent : AlnGraphics::RenderScales) {
                    const std::string value = std::to_string(percent);
                    options.push_back({value, value + "%"});
                }
                ui.Combo("Render scale", "Reduces the 3D resolution while keeping the HUD at the game's output size.",
                         kRenderScaleKey, "100", options);
            }
        }
        ui.Toggle("Sharpening",
                  dlss_selected ? "Applies to the FSR 3.1 fallback when DLSS is unavailable." : kSharpenHelp,
                  kSharpenKey, true, "Off", "On");
        ImGui::BeginDisabled(!settings_.GetBool(kSharpenKey, true));
        ui.SliderInt("Sharpening strength", "How strong the sharpening is.", kSharpenStrengthKey, 75, 0, 100, "%d%%", 5);
        ImGui::EndDisabled();
        ui.Toggle("Anti-aliasing", kAntiAliasingHelp, kAntiAliasingKey, false, "Off", "SMAA");
        ui.Combo("Texture filtering", kAnisotropyHelp, kAnisotropyKey, "0",
                 {{"0", "Game"}, {"2", "2x"}, {"4", "4x"}, {"8", "8x"}, {"16", "16x"}});
        ui.Toggle("GPU Performance (Experimental)", kGpuPerformanceHelp, kGpuWriteThroughKey, false, "Off (Default)",
                  "On");
        ui.Spacer(4);
        ui.Help(VisualDiagnosticsHelp(settings_).c_str());
        ui.EndRows();
    }

    // Only free keys are listed; the list opens up or down where it fits and scrolls inside the window at any scale.
    void VisualDiagKeyRow(trg::Ui& ui) {
        ui.Row("Visual Diagnostics Shortcut", kVisualDiagKeyHelp);
        const std::string saved = settings_.Get(kVisualDiagKeyKey, ALN_VISUAL_DIAG_KEY_DEFAULT);
        const bool has_cheats = UsesLegacyServices();
        const std::vector<VisualDiagKeyChoice> choices = VisualDiagKeyChoices(settings_, has_cheats);
        std::string preview = saved;
        for (const VisualDiagKeyChoice& choice : choices) {
            if (choice.value == saved) preview = choice.label;
        }
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float top = ImGui::GetCursorScreenPos().y;
        const float below = viewport->WorkPos.y + viewport->WorkSize.y - (top + ImGui::GetFrameHeight());
        const float above = top - viewport->WorkPos.y;
        const float room = std::max(std::max(below, above) - ImGui::GetStyle().WindowPadding.y * 2.0f,
                                    ImGui::GetFrameHeight() * 3.0f);
        ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, room));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##visual_diagnostics_key", preview.c_str(), ImGuiComboFlags_HeightLarge)) {
            for (const VisualDiagKeyChoice& choice : choices) {
                const bool on = choice.value == saved;
                if (ImGui::Selectable(choice.label.c_str(), on) && !on) {
                    settings_.Set(kVisualDiagKeyKey, choice.value);
                }
                if (on) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        const int key = SavedVisualDiagKey(settings_);
        if (const std::string used = VisualDiagKeyConflict(settings_, key, has_cheats); !used.empty()) {
            ui.Help((KeyDisplayName(key) + Tr(" is also the ") + used + Tr(" key. Choose another key.")).c_str());
        }
    }

    // An older pair no choice stores is shown as Custom and kept until the player picks a choice.
    void FrameRateCombo() {
        const frame_rate::Config saved = SavedFrameRate(settings_);
        const frame_rate::Choice* current = frame_rate::ChoiceOf(saved);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##frame_rate", Tr(frame_rate::Label(saved)).c_str(), ImGuiComboFlags_HeightLarge)) {
            for (const frame_rate::Choice& choice : frame_rate::kChoices) {
                const bool on = &choice == current;
                if (ImGui::Selectable(Tr(choice.label), on) && !on) {
                    ChooseFrameRate(settings_, choice);
                }
                if (on) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
    }

    void PageGameplay(trg::Ui& ui) {
        const std::string_view title_id = build_ ? build_->title_id : "";
        std::vector<trg::Option> languages{{kDefaultGameLanguage, "System language"}};
        for (const auto& language : GameLanguagesForTitle(title_id)) {
            languages.push_back({language.locale, language.name});
        }
        ui.Combo("Game language", "Applies at launch. Uses English voices when localized voices are unavailable.",
                 GameLanguageKeyForTitle(title_id), kDefaultGameLanguage, languages);
        if (!build_ || build_->tearaway_display) {
            std::vector<trg::Option> rates;
            for (const auto& rate : AlnGraphics::TearawayGameplayRates) {
                rates.push_back({std::string(rate.value), std::string(rate.label)});
            }
            ui.Combo(frame_rate::kTearawayRateLabel, frame_rate::kTearawayRateHelp,
                     frame_rate::kTearawayRateKey, "60", rates);
        }
        if (build_ && build_->frame_rate) {
            ui.Row("Frame rate", frame_rate::kHelp);
            FrameRateCombo();
        } else {
            std::vector<trg::Option> choices;
            for (const auto& rate : frame_rate::kPresentationChoices) choices.push_back({rate.id, rate.label});
            ui.Combo(frame_rate::kPresentationLabel, frame_rate::kPresentationHelp, kFrameRateKey, "60", choices);
        }
        ui.Toggle("Frame rate in title", kShowFpsTitleHelp, kShowFpsTitleKey, false, "Off", "On");
        ui.Toggle("Render resolution in title", kShowResolutionTitleHelp, kShowResolutionTitleKey, false, "Off", "On");
        ui.Toggle("Frame counter", kFrameCounterHelp, kShowFrameCounterKey, false, "Hidden", "Shown");
        if (build_ && skip_intro_site(BuildKey(*build_).c_str())) {
            ui.Toggle("Skip Intro", kSkipIntroHelp, kSkipIntroKey, false, "Off", "On");
        }
        if (kSeparateGameProcessAvailable) {
            ui.Toggle("Allow overlay programs", kAllowOverlayProgramsHelp, kAllowOverlayProgramsKey, false, "Off", "On");
        }
        ui.EndRows();
    }

    void PageCheats(trg::Ui& ui) {
        if (OnlinePlayRequested(settings_)) {
            ui.Help(cheats::kOnlineLockoutText);
            ui.EndRows();
            return;
        }
        std::string help = Tr(cheats::kLauncherHelp);
        if (const size_t at = help.find("F10"); at != std::string::npos) {
            help.replace(at, 3, KeyDisplayName(SavedKey(settings_, ALN_KEY_HOTKEY_CHEATS)));
        }
        ui.Help(help.c_str());
        ui.Spacer(6);
        const uint32_t supported = build_ ? cheats::SupportedCheats(BuildKey(*build_)) : 0;
        if (supported == 0) {
            ui.Help(build_ ? (std::string(Tr("Cheats are not available for ")) + build_->label + ".").c_str()
                           : "Cheats are available once a supported game build is installed.");
            ui.Spacer(4);
        }
        DrawCheatRows(ui, supported);
        ui.EndRows();
    }

    void KeepCheatsOffOnline() {
        if (OnlinePlayRequested(settings_) && TurnCheatsOff(settings_)) {
            Log("cheats turned off for Online Play");
        }
    }

    void PageControls(trg::Ui& ui) {
        const bool has_legacy_controls = UsesLegacyServices();
        if (has_legacy_controls) {
            ui.Combo("Controller prompts", kControllerPromptsHelp, kControllerPromptsKey, kDefaultControllerPrompts,
                     {{kPromptsPlayStation, "PlayStation (Original)"}, {kPromptsXbox, "Xbox"}});
            if (aln_menu_button_site(BuildKey(*build_).c_str())) {
                ui.Toggle("Asian Menu Buttons", AsianMenuButtonsHelp().c_str(), kAsianMenuButtonsKey, false, "Off", "On");
            }
        } else {
            ui.Combo("Controller prompts", "Auto switches between your keyboard and mouse and player 1's controller as you play. Xbox and PlayStation lock the symbols. Changes apply at launch.",
                     kTearawayControllerPromptsKey, kPromptsAuto,
                     {{kPromptsAuto, "Auto"}, {kPromptsXbox, "Xbox"}, {kPromptsPlayStation, "PlayStation"}});
            std::vector<trg::Option> sensitivity;
            for (const auto& option : AlnInput::Sensitivities) {
                sensitivity.push_back({std::string(option.value), std::string(option.label)});
            }
            ui.Combo("Gyro sensitivity", AlnInput::GyroHelp, AlnInput::GyroKey, "100", sensitivity);
            ui.Combo("Virtual touchpad sensitivity", AlnInput::TouchHelp, AlnInput::TouchKey, "100", sensitivity);
            ui.Combo("Mouse camera sensitivity", AlnInput::MouseCameraHelp, AlnInput::MouseCameraKey, "100", sensitivity);
        }
        ui.Info("Controller", "PlayStation and Xbox controllers recognized by SDL work automatically.");
        ui.Info("Touchpad on Xbox",
                "Press RB for drums and presents. Hold RB and flick the right stick to swipe. View / Back acts as R1.");
        ui.Info("Draw with a controller",
                "On Xbox, hold the left stick button, then hold RB and draw with the right stick. Release RB to lift.");
        ui.Info("Mouse camera", AlnInput::MouseLookHelp);
        ui.Info("Draw with the mouse", AlnInput::MouseDrawHelp);
        ui.Info("Guiding Light with mouse",
                "Hold the right mouse button and move the mouse while the light is available. Release to drop what you are dragging.");
        ui.Info("Xbox motion controls",
                "Hold RT and move the right stick to aim the Guiding Light. Hold LT and move the right stick to tilt the world.");
        ui.Info("Keyboard", "Controls player 1 alongside the controller.");
        if (ui.ConfirmRow("Keyboard defaults", "Puts the keyboard controls and the port hotkeys back to their defaults.",
                          "Reset to defaults", "Put every key back to its default?", "Reset")) {
            ResetKeys(settings_);
            ui.SetStatus("Save or press Play to apply the default keys.");
        }
        if (ui.Section("Keyboard controls", true)) {
            ui.Help("Click a key, then press the new one. Esc cancels. A key can be used for more than one control.");
            for (int action = 0; action < ALN_KEY_FIRST_HOTKEY; ++action) {
                KeyRow(ui, static_cast<AlnKeyAction>(action));
            }
        }
        if (ui.Section("Port hotkeys", true)) {
            ui.Info("Options menu", KeyDisplayName(ALN_OPTIONS_MENU_SCANCODE).c_str());
            ui.Info("Frame counter", KeyDisplayName(ALN_FRAME_COUNTER_SCANCODE).c_str());
            for (int action = ALN_KEY_FIRST_HOTKEY; action < ALN_KEY_COUNT; ++action) {
                if (action != ALN_KEY_HOTKEY_CHEATS || has_legacy_controls) {
                    KeyRow(ui, static_cast<AlnKeyAction>(action));
                }
            }
            VisualDiagKeyRow(ui);
        }
        if (ui.Section("Controller shortcuts", true)) {
            std::vector<trg::Option> shortcuts;
            for (int i = 0; i < ALN_OPTIONS_SHORTCUT_COUNT; ++i) {
                shortcuts.push_back({aln_options_shortcut(i)->key, aln_options_shortcut(i)->label});
            }
            ui.Combo("Options Menu Shortcut", kOptionsMenuShortcutHelp, kControllerOptionsMenuKey,
                     aln_options_shortcut(ALN_OPTIONS_SHORTCUT_DEFAULT)->key, shortcuts);
        }
    }

    bool UsesLegacyServices() const {
        return build_ && (std::string_view(build_->title_id) == "CUSA00062" || std::string_view(build_->title_id) == "CUSA04430");
    }

    std::string AsianMenuButtonsHelp() const {
        const bool xbox = settings_.Get(kControllerPromptsKey, kDefaultControllerPrompts) == kPromptsXbox;
        const char* cross = Tr(xbox ? "A" : "Cross");
        const char* circle = Tr(xbox ? "B" : "Circle");
        char text[320];
        std::snprintf(text, sizeof(text), Tr(kAsianMenuButtonsHelp), cross, circle, circle, cross);
        return text;
    }

    void KeyRow(trg::Ui& ui, AlnKeyAction action) {
        const std::optional<ImGuiKey> key = ui.KeyBindRow(Tr(aln_key_actions[action].label), nullptr,
                                                          KeyDisplayName(SavedKey(settings_, action)));
        if (!key) {
            return;
        }
        if (const int scancode = ScancodeOf(*key)) {
            SetKey(settings_, action, scancode);
            if (scancode == SavedVisualDiagKey(settings_)) {
                ui.SetStatus(KeyDisplayName(scancode) + Tr(" is also the Visual Diagnostics Shortcut (Controls page): "
                                                           "in the game it turns Visual Diagnostics On and Off."));
            }
        } else {
            ui.SetStatus("That key cannot be used.");
        }
    }

    std::filesystem::path UserDir() const { return PathFromUtf8(config_.user_dir ? config_.user_dir : "user"); }

    void PollOnline() {
        if (!UsesLegacyServices()) return;
        online_page_->Tick(settings_, build_ && files_ == GameFileState::kValid ? BuildKey(*build_) : std::string(),
                           ImGui::GetTime());
        const std::optional<std::string> squad = online_page_->TakePlayRequest();
        if (!squad) return;
        if (online_page_->PlayNeedsTest(settings_)) {
            online_page_->PointToConnectionTest();
            launcher_->SetStatus(Tr("Run the Connection test, then press PLAY: the game joins ") + *squad +
                                     Tr("'s squad if it starts within 10 minutes."),
                                 10.0);
            return;
        }
        launcher_->SetStatus(Tr("Starting the game to join ") + *squad + Tr("'s squad..."), 6.0);
        RequestPlay();
    }

    void PageOnline(trg::Ui& ui) { online_page_->Draw(ui); }

    void PageTrophies(trg::Ui& ui) {
        const bool ready = files_ == GameFileState::kValid;
        const std::string_view title_id = ready && build_ ? build_->title_id : "";
        trophy_page_->SetGame(ready ? paths_.app0 : std::filesystem::path(), title_id,
                              settings_.Get(GameLanguageKeyForTitle(title_id), kDefaultGameLanguage));
        trophy_page_->Draw(ui);
    }

    IncidentPage::Places IncidentPlaces() const {
        const std::filesystem::path logs = PathFromUtf8(config_.logs_dir ? config_.logs_dir : "logs");
        const std::filesystem::path running = config_.log_file ? PathFromUtf8(config_.log_file) : std::filesystem::path();
        return {logs, running, UserDir(), {InstallDir(), UserDir().parent_path(), logs.parent_path()}};
    }

    ReportFacts CurrentReportFacts() const {
        static const std::string operating_system = OperatingSystemText();
        const bool known = build_ && files_ == GameFileState::kValid;
        const std::string name =
            known ? BuildDisplayName(*build_) + (alias_ ? std::string(" (") + alias_->name + ")" : "") : "Not installed";
        return {ALN_PORT_VERSION, name, known ? build_->version : "", known ? build_->title_id : "", operating_system};
    }

    void PageBugReport(trg::Ui& ui) { incident_page_->Draw(ui, CurrentReportFacts()); }

    void StartProfileTask(const char* label, const char* success, std::function<ProfileToolResult()> job) {
        if (profile_task_.running()) return;
        profile_success_ = success;
        profile_task_.Start(label, [job = std::move(job)](trg::Task&) {
            const auto result = job();
            if (result.error.empty()) trg::OpenInFileManager(Utf8(result.path));
            return result.error;
        });
    }

    void RestoreSaveBackup(const std::filesystem::path& backup) {
        StartProfileTask("Restoring saves...", "Saves restored.",
                         [user = UserDir(), backup] { return RestoreSaves(user, backup); });
    }

    void PageAbout(trg::Ui& ui) {
        ui.Paragraph("An unofficial native PC port of Tearaway Unfolded. Use your own PlayStation 4 game files.");
        ui.Spacer(4);
        std::error_code ec;
        if (std::filesystem::is_directory(paths_.app0, ec)) {
            ui.FolderRow("Game files", "Where the prepared game is read from.", "Open game folder", Utf8(paths_.app0));
        }
        const auto user = UserDir();
        std::filesystem::create_directories(user, ec);
        ui.FolderRow("Saves and settings", "Settings, saves and caches.", "Open user folder", Utf8(user));
        ui.Heading("Save backups");
        ImGui::BeginDisabled(profile_task_.running());
        if (ui.ButtonRow("Back up saves", "Make a dated copy of this profile's saves with the game closed.",
                         "Create backup")) {
            StartProfileTask("Backing up saves...", "Save backup created.", [user] { return BackUpSaves(user); });
        }
        if (ui.ConfirmRow("Restore saves", "Choose a Tearaway Native backup with the game closed.", "Restore backup...",
                          "Restore saves from a backup? Your current saves are kept as a separate backup.",
                          "Choose backup...")) {
            if (UseBuiltInChooser() && !browser_.active()) {
                browsing_restore_ = true;
                browser_.Open(user / kSaveBackupsFolder, InstallSource::kFolder, "Select a Tearaway Native save backup",
                              "Select the dated backup folder.");
            } else if (!browser_.active()) {
                const std::string selected = trg::BrowseForFolder(Tr("Select a Tearaway Native save backup"));
                if (!selected.empty()) RestoreSaveBackup(PathFromUtf8(selected));
            }
        }
        const auto backups = user / kSaveBackupsFolder;
        if (std::filesystem::is_directory(backups, ec)) {
            ui.FolderRow("Backup folder", nullptr, "Open backups", Utf8(backups));
        }
        ImGui::EndDisabled();
        if (profile_task_.running()) ui.Paragraph(profile_task_.label().c_str());
        ui.Heading("Profile settings");
        if (ui.ButtonRow("Settings file", "Show the saved settings in the file manager.", "Show settings file")) {
            if (std::filesystem::is_regular_file(settings_.file(), ec)) {
                trg::OpenInFileManager(Utf8(settings_.file()));
            } else {
                ui.SetStatus("Change a setting and press Save to create the settings file.");
            }
        }
        if (ui.ConfirmRow("Reset settings", "Restore the port defaults for this profile on Save or Play.",
                          "Reset to defaults", "Reset this profile's port settings?", "Reset")) {
            settings_.ResetToDefaults();
            launcher_->SetStatus("Settings reset to defaults. Save or press Play to keep them.", 6.0);
            Log("settings reset to defaults (pending)");
        }
        ui.Heading("Diagnostics");
        ui.Toggle("Detailed logging", "Keeps normal session logs after exiting. Logs from crashes are retained.",
                  kDetailedLoggingKey, true);
        ImGui::BeginDisabled(!settings_.GetBool(kDetailedLoggingKey, true));
        ui.Toggle("Trace PS4 calls", "Requires Detailed logging. Logs runtime call counts every two seconds. "
                  "Use for troubleshooting only. May affect performance.", kTraceImportsKey, false);
        ImGui::EndDisabled();
        if (ui.ButtonRow("Logs folder", "Open the folder containing session and crash logs", "Open logs folder")) {
            OpenLogsFolder();
        }
        ImGui::BeginDisabled(profile_task_.running());
        if (ui.ButtonRow("Diagnostics report", "Save a local report from a recent session with personal details filtered.",
                         "Export diagnostics")) {
            auto places = IncidentPlaces();
            places.install_folders.push_back(paths_.app0);
            places.install_folders.push_back(paths_.image_dir);
            StartProfileTask("Exporting diagnostics...", "Diagnostics report exported.",
                             [places = std::move(places), facts = CurrentReportFacts()] {
                                 return ExportDiagnostics(places.user_dir, places.logs_dir, places.running_log,
                                                          facts, places.install_folders);
                             });
        }
        ImGui::EndDisabled();
        const bool installed = files_ == GameFileState::kValid && build_;
        pipeline_report_page_.Draw(ui, user, installed ? build_->title_id : "",
                                   installed ? build_->version : "");
#ifdef _WIN32
        const char* platform = "Windows x64";
#else
        const char* platform = "Linux x86-64 (experimental)";
#endif
        ui.InfoGrid({{"Port version", ALN_PORT_VERSION},
                     {"Game", InstalledGameName(files_, build_)},
                     {"Game renderer", "Vulkan"},
                     {"Platform", platform}});
        char libraries[96];
        std::snprintf(libraries, sizeof(libraries), "SDL %d.%d.%d  \xC2\xB7  Dear ImGui %s  \xC2\xB7  TRG Launcher %s",
                      SDL_VERSIONNUM_MAJOR(SDL_GetVersion()), SDL_VERSIONNUM_MINOR(SDL_GetVersion()),
                      SDL_VERSIONNUM_MICRO(SDL_GetVersion()), IMGUI_VERSION, ALN_TRG_LAUNCHER_VERSION);
        ui.Info("Libraries", libraries);
        ui.Link("Original PC runtime by saulob", kRuntimeAuthorUrl);
    }

    void OpenLogsFolder() {
        if (!config_.logs_dir || !*config_.logs_dir) {
            Log("could not open the logs folder: no logs directory is configured");
            launcher_->SetStatus("Could not open the logs folder.", 6.0);
            return;
        }
        std::error_code ec;
        std::filesystem::path folder = PathFromUtf8(config_.logs_dir);
        std::filesystem::create_directories(folder, ec);
        if (!std::filesystem::is_directory(folder, ec)) {
            Log("could not create the logs folder %s: %s", Utf8(folder).c_str(), ec.message().c_str());
            const std::filesystem::path parent = folder.parent_path();
            ec.clear();
            if (parent.empty() || !std::filesystem::is_directory(parent, ec)) {
                launcher_->SetStatus("Could not open the logs folder.", 6.0);
                return;
            }
            folder = parent;
        }
        trg::OpenInFileManager(Utf8(folder));
    }

    const AlnLauncherConfig& config_;
    LauncherSettings& settings_;
    GamePaths paths_;
    GameFileState files_;
    const GameBuild* build_ = nullptr;
    const PackageAlias* alias_ = nullptr;
    std::string eboot_sha256_;
    LauncherHost host_;
    AlnPng::Image header_art_image_;
    ImTextureID header_art_{};
    int header_art_width_ = 0;
    int header_art_height_ = 0;
    float header_art_aspect_ = kHeaderArtAspect;
    std::map<std::pair<PageId, int>, ImTextureID> page_icons_;
    std::vector<Display> displays_;
    std::vector<std::string> gpu_names_;
    GraphicsCards cards_;
    GraphicsDetection graphics_detection_;
    bool graphics_retry_ = false;
    trg::Fonts fonts_;
    std::unique_ptr<trg::Launcher> launcher_;
    std::unique_ptr<trg::update::UpdateController> updater_;
    std::unique_ptr<DlcPage> dlc_page_;
    std::unique_ptr<TrophyPage> trophy_page_;
    std::unique_ptr<OnlinePage> online_page_;
    std::unique_ptr<IncidentPage> incident_page_;
    PlayAttemptDetector play_attempts_;
    PlayGate play_;
    ProblemDialog problem_;
    PlacementTracker placement_;
    double play_started_ = 0.0;
    enum class InstallJobKind { kGame, kDlcSingle, kDlcFolder };
    InstallJobKind install_job_ = InstallJobKind::kGame;
    std::shared_ptr<InstallResult> outcome_;
    std::shared_ptr<DlcBatchResult> dlc_batch_outcome_;
    std::mutex dlc_progress_mutex_;
    std::string dlc_active_item_;
    trg::Task install_;
    trg::Task profile_task_;
    PipelineReportPage pipeline_report_page_;
    const char* profile_success_ = "";
#ifdef _WIN32
    std::filesystem::path dlss_directory_;
    trg::Task dlss_install_;
#endif
    PackageBrowser browser_;
    PackageKind browsing_for_ = PackageKind::kBase;
    bool browsing_folder_ = false;
    bool browsing_restore_ = false;
    std::string install_failure_;
    std::string install_failure_text_;
    std::vector<InstalledBuild> installed_builds_;
    std::string install_source_; // the package of the running game installation, empty for a version switch
    PackageKind install_kind_ = PackageKind::kBase;
    std::string replace_source_; // an update the player may lay over the base in place of a complete package
    bool skip_finish_save_ = false;
    bool game_process_started_ = false;
};

// The launcher window could not open: the player is told through the system's own message box, and no game starts.
AlnLauncherResult ReportLauncherFailure(const std::string& detail) {
    std::fprintf(stderr, "Launcher: could not open its window; the game was not started\n");
    ShowNativeError(kPortName, detail + "\n\nThe game was not started.");
    return ALN_LAUNCHER_BLOCKED;
}

AlnLauncherResult ExplainInWindow(const AlnLauncherConfig& config, const char* topic, const char* cause, const char* advice) {
    LauncherHost host;
    HostOptions options;
    options.title = kPortName;
    options.renderer_option = config.launcher_renderer;
    options.width = 640;
    options.height = 300;
    options.min_width = 360;
    options.min_height = 220;
    if (!host.Open(options)) {
        const std::string text = std::string(topic) + ": " + cause + " " + advice;
        std::fprintf(stderr, "%s\n", text.c_str());
        ShowNativeError(kPortName, text);
        return ALN_LAUNCHER_BLOCKED;
    }
    const trg::Fonts fonts = trg::LoadSystemFonts(18.0f);
    const trg::Theme theme = LauncherTheme();
    ProblemDialog dialog;
    dialog.Show(cause, advice);
    host.BeginFrame();
    dialog.Draw(fonts, theme);
    host.EndFrame(theme.bg);
    host.Show();
    while (dialog.open() && host.WaitForFrame()) {
        host.BeginFrame();
        dialog.Draw(fonts, theme);
        host.EndFrame(theme.bg);
    }
    return ALN_LAUNCHER_BLOCKED;
}

// Play without the launcher on screen: the same checks, explained in a window of its own.
AlnLauncherResult PlayOrExplain(const AlnLauncherConfig& config, const LauncherSettings& settings) {
    char cause[320] = "", advice[320] = "";
    if (config.check_graphics && !config.check_graphics(cause, sizeof(cause), advice, sizeof(advice))) {
        return ExplainInWindow(config, "Graphics", cause, advice);
    }
    if (!SeparateGameProcess(config, settings)) {
        return ALN_LAUNCHER_PLAY;
    }
    std::string error;
    if (StartGameProcess(config, settings, error)) {
        return ALN_LAUNCHER_GAME_STARTED;
    }
    return ExplainInWindow(config, "Launcher", "Could not start the game.", TrValue(error).c_str());
}

} // namespace
} // namespace aln

extern "C" AlnLauncherResult aln_launcher_run(const AlnLauncherConfig* config) {
    using namespace aln;
    const GamePaths paths{PathFromUtf8(config->app0 ? config->app0 : ""), PathFromUtf8(config->image_dir ? config->image_dir : "")};
    LauncherSettings settings(SettingsPath(*config));
    const GameCheck check = CheckAndLog(paths);
    const bool ready = check.state == GameFileState::kValid;
    const bool show_setting = settings.GetBool(kShowLauncherKey, true);
    const bool shift = ShiftHeldAtStart() || config->force_show != 0;
    if (!LauncherWanted(ready, show_setting, shift, config->skip_once != 0)) {
        Log("skipped (show_launcher %s%s)", show_setting ? "on" : "off", config->skip_once ? ", skip requested" : "");
        return PlayOrExplain(*config, settings);
    }
    Log("settings file %s", Utf8(settings.file()).c_str());
    Log("opening: %s%s%s", ready ? "game ready" : "game files not ready", show_setting ? ", show_launcher on" : "",
        shift ? ", Shift held or --launcher" : "");

    LauncherApp app(*config, settings, paths, check);
    Outcome outcome = Outcome::kRunning;
    if (!app.Run(outcome)) {
        return ReportLauncherFailure(app.failure_text());
    }
    if (app.game_process_started()) {
        return ALN_LAUNCHER_GAME_STARTED;
    }
    return outcome == Outcome::kPlay ? ALN_LAUNCHER_PLAY : ALN_LAUNCHER_QUIT;
}
