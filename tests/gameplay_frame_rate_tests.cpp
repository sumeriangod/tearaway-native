// ALN-FPS-UI: the one Frame rate setting (src/aln_frame_rate_choice.h) as the launcher, the game start, the video core's
// settings reader, the presentation filter and the in-game Options menu see it; ALN-AWMHBY: gameplay_frame_rate as the
// game start reads it. Settings files live in a guarded folder inside the build tree.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>

#include "aln_frame_pacing.h"
#include "aln_frame_rate.h"
#include "aln_frame_rate_choice.h"
#include "aln_launcher.h"
#include "aln_options_menu.h"
#include "settings.h"
#include "tearaway_pad_prompts.h"
#include "test_root_guard.h"
#include "utf8.h"

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(cond)                                             \
    do {                                                        \
        ++g_checks;                                             \
        if (!(cond)) {                                          \
            std::printf("FAIL line %d: %s\n", __LINE__, #cond); \
            ++g_failures;                                       \
        }                                                       \
    } while (0)

namespace fs = std::filesystem;
namespace fr = aln::frame_rate;
constexpr char kLeaf[] = "gameplay-frame-rate-tests";

AlnTestTemp fixture{};

std::string RootPath() {
    return fixture.path;
}

bool PrepareRoot() {
    return aln_test_temp_create(&fixture, kLeaf, ALN_SOURCE_DIR);
}

std::string WriteSettings(const std::string& name, const std::string& text) {
    const std::string path = RootPath() + "/" + name;
    std::ofstream(path, std::ios::binary) << text;
    return path;
}

std::string ReadText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

bool Same(fr::Config a, fr::Config b) {
    return a.gameplay == b.gameplay && a.presented == b.presented;
}

fr::Config Launcher(const std::string& path) {
    return aln::SavedFrameRate(aln::LauncherSettings(aln::PathFromUtf8(path)));
}

fr::Config VideoCore(const std::string& path, bool* found = nullptr) {
    AlnSettings::Values values;
    const bool read = AlnSettings::Read(path, values);
    if (found) {
        *found = read;
    }
    return {values.gameplay_frame_rate.load(), values.frame_rate.load()};
}

std::string ValueOf(const std::string& key, const std::string& path) {
    std::ifstream in(path);
    std::string found;
    for (std::string line; std::getline(in, line);) {
        std::string k, v;
        if (AlnSettings::ParseLine(line, k, v) && k == key) {
            found = v;
        }
    }
    return found;
}

// New frames reaching the window a second over ten seconds of 60 Hz vblanks. The driver takes a flip only on a vblank
// where count % (flip_rate + 1) == 0: the scripts' 29.97 is flip_rate 1, their 59.94 flip_rate 0. `every` is how many
// vblanks the game's own frames take (a slow host takes more).
int ShownPerSecond(int frame_rate, int flip_rate, int every) {
    AlnFramePacing::FlipFilter filter;
    int shown = 0;
    std::uint64_t next = 0;
    for (std::uint64_t vblank = 0; vblank < 600; ++vblank) {
        if (vblank < next || vblank % std::uint64_t(flip_rate + 1) != 0) {
            continue;
        }
        next = vblank + std::uint64_t(every);
        shown += filter.Presents(frame_rate, vblank) ? 1 : 0;
    }
    return shown / 10;
}

constexpr int kGameplayFlipRate = 1;
constexpr int kMenuFlipRate = 0;

void TestChoices() {
    CHECK(std::size(fr::kChoices) == AlnFramePacing::kFrameRateModes.size());
    std::set<std::pair<int, int>> pairs;
    for (size_t i = 0; i < std::size(fr::kChoices); ++i) {
        const fr::Choice& choice = fr::kChoices[i];
        CHECK(std::string(choice.id) == std::to_string(AlnFramePacing::kFrameRateModes[i]));
        CHECK(AlnFramePacing::IsFrameRateMode(choice.presented));
        CHECK(aln::IsValidSetting(aln::kFrameRateKey, std::to_string(choice.presented)));
        CHECK(aln::IsValidSetting(aln::kGameplayFrameRateKey, std::to_string(choice.gameplay)));
        CHECK(fr::ChoiceOf(fr::ConfigOf(choice)) == &choice && fr::Find(choice.id) == &choice);
        pairs.insert({choice.gameplay, choice.presented});
    }
    CHECK(pairs.size() == std::size(fr::kChoices));
    CHECK(fr::Find("75") == nullptr && fr::Find("") == nullptr);
    CHECK(std::string(fr::kChoices[0].label) == "30 FPS (Original, Recommended)");
    CHECK(std::string(fr::kChoices[1].label) == "60 FPS (Enhanced)");
    CHECK(std::string(fr::kChoices[2].label) == "90 FPS (60 FPS gameplay + repeats)");
    CHECK(std::string(fr::kChoices[3].label) == "120 FPS (60 FPS gameplay + repeats)");
    CHECK(std::string(fr::kChoices[7].label) == "Unlimited (60 FPS gameplay + repeats)");
    CHECK(std::string(fr::kHelp) ==
          "30 FPS is the original game speed and is recommended for better stability and fewer slowdowns, higher frame "
          "rates require more performance");

    CHECK(Same(fr::ConfigOf(*fr::Find("30")), {30, 60}));
    CHECK(Same(fr::ConfigOf(*fr::Find("60")), {60, 60}));
    for (const int presented : {90, 120, 144, 165, 240, 0}) {
        const fr::Choice* choice = fr::Find(std::to_string(presented));
        CHECK(choice && Same(fr::ConfigOf(*choice), {60, presented}));
        const std::string label = choice ? choice->label : "";
        CHECK(label.find("60 FPS gameplay + repeats") != std::string::npos && label.find("Original") == std::string::npos);
    }

    for (const fr::Config custom : {fr::Config{30, 30}, {30, 90}, {30, 120}, {30, 0}, {60, 30}}) {
        CHECK(fr::ChoiceOf(custom) == nullptr);
    }
    CHECK(fr::ChoiceOf({60, 75}) == nullptr && fr::ChoiceOf({45, 60}) == nullptr);
    CHECK(fr::Label({30, 120}) == "Custom (30 FPS gameplay, 120 FPS shown)");
    CHECK(fr::Label({30, 0}) == "Custom (30 FPS gameplay, Unlimited shown)");
    CHECK(fr::Label({30, 30}) == "Custom (30 FPS gameplay, 30 FPS shown)");
    CHECK(fr::Label({60, 30}) == "Custom (60 FPS gameplay, 30 FPS shown)");
}

// What each choice shows, through the production flip filter and repeat cadence.
void TestPresentation() {
    const int original = fr::Find("30")->presented;
    CHECK(ShownPerSecond(original, kGameplayFlipRate, 1) == 30);
    CHECK(ShownPerSecond(original, kMenuFlipRate, 1) == 60);
    CHECK(AlnFramePacing::RepeatCadenceHz(original, 144.0) == 0u && !AlnFramePacing::IsHighRate(original));

    const int enhanced = fr::Find("60")->presented;
    CHECK(ShownPerSecond(enhanced, kMenuFlipRate, 1) == 60);
    CHECK(AlnFramePacing::RepeatCadenceHz(enhanced, 144.0) == 0u);

    const int high = fr::Find("120")->presented;
    CHECK(ShownPerSecond(high, kMenuFlipRate, 1) == 60);
    CHECK(AlnFramePacing::RepeatCadenceHz(high, 120.0) == 120u && AlnFramePacing::RepeatCadenceHz(high, 144.0) == 120u);
    CHECK(AlnFramePacing::RepeatCadenceHz(high, 60.0) == 0u);
    CHECK(AlnFramePacing::RepeatCadenceHz(fr::Find("90")->presented, 144.0) == 90u);
    CHECK(AlnFramePacing::RepeatCadenceHz(fr::Find("0")->presented, 0.0) == unsigned(AlnFramePacing::kUnlimitedCadenceHz));

    // ALN-ISSUE5: a slow game is never halved, at the Original choice or at an older Custom 30.
    CHECK(ShownPerSecond(original, kGameplayFlipRate, 3) == 15);
    CHECK(ShownPerSecond(original, kMenuFlipRate, 3) == 20);
    CHECK(ShownPerSecond(30, kGameplayFlipRate, 1) == 30 && ShownPerSecond(30, kGameplayFlipRate, 3) == 15);
    CHECK(ShownPerSecond(30, kMenuFlipRate, 1) == 30 && ShownPerSecond(30, kMenuFlipRate, 3) == 20);
}

void TestFreshInstall() {
    const std::string missing = RootPath() + "/missing.ini";
    CHECK(Same(Launcher(missing), {30, 60}));
    CHECK(fr::ChoiceOf(Launcher(missing)) == &fr::kChoices[0]);
    CHECK(aln_gameplay_frame_rate(nullptr) == ALN_GAMEPLAY_FPS_ORIGINAL);
    CHECK(aln_gameplay_frame_rate("") == ALN_GAMEPLAY_FPS_ORIGINAL);
    CHECK(aln_gameplay_frame_rate(missing.c_str()) == ALN_GAMEPLAY_FPS_ORIGINAL);
    bool found = true;
    CHECK(Same(VideoCore(missing, &found), {30, 60}) && !found);
    const AlnSettings::Values defaults;
    CHECK(defaults.gameplay_frame_rate == fr::kDefaultGameplay && defaults.frame_rate == fr::kDefaultPresented);
    CHECK(AlnFramePacing::ParseFrameRate("") == fr::kDefaultPresented);

    const auto managed = aln::ManagedSettings();
    const auto default_of = [&](std::string_view key) {
        const auto it = std::find_if(managed.begin(), managed.end(), [&](const aln::ManagedSetting& s) { return s.key == key; });
        return it == managed.end() ? std::string("(none)") : std::string(it->default_value);
    };
    CHECK(default_of(aln::kFrameRateKey) == std::to_string(fr::kDefaultPresented));
    CHECK(default_of(aln::kGameplayFrameRateKey) == std::to_string(fr::kDefaultGameplay));
    CHECK(std::string(aln::kDefaultGameplayFrameRate) == "30");

    const std::string path = WriteSettings("reset.ini", "frame_rate = 120\ngameplay_frame_rate = 60\n");
    aln::LauncherSettings settings(aln::PathFromUtf8(path));
    settings.ResetToDefaults();
    CHECK(Same(aln::SavedFrameRate(settings), {30, 60}));
    CHECK(settings.Save() && Same(Launcher(path), {30, 60}) && Same(VideoCore(path), {30, 60}));
}

void TestLauncherChoice() {
    const std::string path = WriteSettings("choice.ini", "skip_intro = 1\n");
    for (const fr::Choice& choice : fr::kChoices) {
        aln::LauncherSettings settings(aln::PathFromUtf8(path));
        aln::ChooseFrameRate(settings, choice);
        CHECK(fr::ChoiceOf(aln::SavedFrameRate(settings)) == &choice);
        CHECK(settings.Save());
        CHECK(Same(Launcher(path), fr::ConfigOf(choice)) && Same(VideoCore(path), fr::ConfigOf(choice)));
        CHECK(ValueOf("frame_rate", path) == std::to_string(choice.presented));
        CHECK(ValueOf("gameplay_frame_rate", path) == std::to_string(choice.gameplay));
        CHECK(aln_gameplay_frame_rate(path.c_str()) == choice.gameplay);
        CHECK(ValueOf("skip_intro", path) == "1");
    }
}

// Files written by older versions: the launcher and the game agree, a pair no choice stores is kept, and 30 Original
// never turns into Enhanced on its own.
void TestLegacyFiles() {
    struct Case {
        const char* text;
        fr::Config expected;
        const char* choice; ///< nullptr: Custom
    };
    const Case cases[] = {
        {"", {30, 60}, "30"},
        {"skip_intro=1\n", {30, 60}, "30"},
        {"frame_rate = 60\n", {30, 60}, "30"},
        {"frame_rate=30\n", {30, 30}, nullptr},
        {"frame_rate=120\n", {30, 120}, nullptr},
        {"gameplay_frame_rate=30\nframe_rate=120\n", {30, 120}, nullptr},
        {"frame_rate=0\ngameplay_frame_rate=30\n", {30, 0}, nullptr},
        {"gameplay_frame_rate=60\n", {60, 60}, "60"},
        {"gameplay_frame_rate=30\n", {30, 60}, "30"},
        {"frame_rate=90\ngameplay_frame_rate=60\n", {60, 90}, "90"},
        {"gameplay_frame_rate=60\nframe_rate=30\n", {60, 30}, nullptr},
        {"frame_rate=75\n", {30, 60}, "30"},
        {"frame_rate=75\ngameplay_frame_rate=60\n", {60, 60}, "60"},
        {"gameplay_frame_rate=45\nframe_rate=144\n", {30, 144}, nullptr},
        {"frame_rate=30\r\ngameplay_frame_rate=30\r\n", {30, 30}, nullptr},
    };
    int index = 0;
    for (const Case& c : cases) {
        const std::string path = WriteSettings("legacy" + std::to_string(index++) + ".ini", c.text);
        CHECK(Same(Launcher(path), c.expected));
        CHECK(Same(VideoCore(path), c.expected));
        CHECK(fr::ChoiceOf(c.expected) == (c.choice ? fr::Find(c.choice) : nullptr));
        CHECK(aln_gameplay_frame_rate(path.c_str()) == c.expected.gameplay);
    }

    const std::string text = "# player file\nframe_rate=120\nfsr1 = 1\n";
    const std::string path = WriteSettings("legacy-kept.ini", text);
    aln::LauncherSettings settings(aln::PathFromUtf8(path));
    settings.Set(aln::kSkipIntroKey, "1");
    CHECK(settings.Save());
    CHECK(Same(Launcher(path), {30, 120}) && ValueOf("gameplay_frame_rate", path).empty());
    CHECK(ReadText(path).find("frame_rate=120\n") != std::string::npos);
    CHECK(aln_gameplay_frame_rate(path.c_str()) == ALN_GAMEPLAY_FPS_ORIGINAL);
}

void TestOptionsRow() {
    using namespace AlnOptions;
    int frame_rate_rows = 0;
    for (const Setting& setting : kSettings) {
        CHECK(std::string(setting.key) != aln::kGameplayFrameRateKey);
        if (std::string(setting.label) == fr::kTearawayRateLabel)
            CHECK(setting.feature == AlnSettings::TearawayFrameClock && setting.apply == Apply::Restart);
        frame_rate_rows += std::string(setting.label) == "Frame rate";
    }
    CHECK(frame_rate_rows == 1);
    const Setting& row = SettingOf(Id::FrameRate);
    CHECK(std::string(row.key) == aln::kFrameRateKey && row.page == Page::Gameplay && row.feature == 0);
    CHECK(std::string(row.help) == fr::kHelp);
    CHECK(row.choices.size() == std::size(fr::kChoices));
    for (size_t i = 0; i < row.choices.size(); ++i) {
        CHECK(row.choices[i].value == fr::kChoices[i].id && row.choices[i].label == fr::kChoices[i].label);
    }
    AlnSettings::Values values;
    ApplyLive(values, Id::FrameRate, "75");
    CHECK(values.frame_rate == fr::kDefaultPresented);
    ApplyLive(values, Id::FrameRate, "120");
    CHECK(values.frame_rate == 120 && values.gameplay_frame_rate == 30);
}

struct Session {
    std::string path;
    AlnSettings::Values values;
    explicit Session(const std::string& name, const std::string& text) : path(WriteSettings(name, text)) {
        AlnSettings::Load(path);
        AlnSettings::Read(path, values);
    }
    fr::Config Saved() const { return Launcher(path); }
};

void TestOptionsChoice() {
    using namespace AlnOptions;
    {
        const auto path = WriteSettings("ps4-trace.ini", "");
        CHECK(!aln_trace_imports(path.c_str()));
        WriteSettings("ps4-trace.ini", "trace_ps4_calls=1\n");
        CHECK(aln_trace_imports(path.c_str()));
        WriteSettings("ps4-trace.ini", "detailed_logging=0\ntrace_ps4_calls=1\n");
        CHECK(!aln_trace_imports(path.c_str()));
    }
    {
        Session game("input-sensitivity.ini", "gyro_sensitivity=0\ntouch_sensitivity=125\nmouse_camera_sensitivity=75\n");
        Options options(game.values);
        CHECK(game.values.gyro_sensitivity == 100 && game.values.touch_sensitivity == 125);
        CHECK(game.values.mouse_camera_sensitivity == 75);
        CHECK(aln::IsValidSetting(AlnInput::MouseCameraKey, "150"));
        CHECK(!aln::IsValidSetting(AlnInput::MouseCameraKey, "151"));
        for (const bool camera : {false, true}) {
            const std::string_view it = AlnInput::MouseModeNotice(camera, "it");
            const std::string_view en = AlnInput::MouseModeNotice(camera, "en");
            CHECK(it.find("rotellina") != it.npos && it.find(camera ? "saltare" : "trascina") != it.npos);
            CHECK(en.find("wheel") != en.npos && en.find(camera ? "jump" : "drag") != en.npos);
            CHECK(en == AlnInput::MouseModeNotice(camera, "fr"));
        }
        CHECK(!options.Choose(Id::MouseCameraSensitivity, "0").changed);
        CHECK(options.Choose(Id::MouseCameraSensitivity, "150").changed && !options.RestartPending());
        CHECK(game.values.mouse_camera_sensitivity == 150 && ValueOf("mouse_camera_sensitivity", game.path) == "150");
        CHECK(!options.Choose(Id::TouchSensitivity, "201").changed);
        CHECK(options.Choose(Id::GyroSensitivity, "50").changed && !options.RestartPending());
        CHECK(options.Choose(Id::TouchSensitivity, "200").changed && !options.RestartPending());
        CHECK(game.values.gyro_sensitivity == 50 && game.values.touch_sensitivity == 200);
        CHECK(ValueOf("gyro_sensitivity", game.path) == "50" && ValueOf("touch_sensitivity", game.path) == "200");
    }
    {
        Session game("menu-original.ini", "");
        Options options(game.values);
        CHECK(options.Shown(Id::FrameRate) == "30" && !options.RestartPending());

        const Outcome sixty = options.Choose(Id::FrameRate, "60");
        CHECK(sixty.changed && sixty.saved);
        CHECK(game.values.frame_rate == 60 && game.values.gameplay_frame_rate == 30);
        CHECK(options.Pending(Id::FrameRate) && options.RestartPending() && options.Shown(Id::FrameRate) == "60");
        CHECK(Same(game.Saved(), {60, 60}) && aln_gameplay_frame_rate(game.path.c_str()) == ALN_GAMEPLAY_FPS_ENHANCED);

        CHECK(options.Choose(Id::FrameRate, "120").changed && game.values.frame_rate == 120);
        CHECK(options.Pending(Id::FrameRate) && Same(game.Saved(), {60, 120}));
        CHECK(!options.Choose(Id::FrameRate, "120").changed && !options.Choose(Id::FrameRate, "75").changed);

        CHECK(options.Choose(Id::FrameRate, "30").changed && game.values.frame_rate == 60);
        CHECK(!options.Pending(Id::FrameRate) && !options.RestartPending() && Same(game.Saved(), {30, 60}));
        CHECK(aln_gameplay_frame_rate(game.path.c_str()) == ALN_GAMEPLAY_FPS_ORIGINAL);
    }
    {
        Session game("menu-enhanced.ini", "gameplay_frame_rate=60\n");
        Options options(game.values);
        CHECK(options.Shown(Id::FrameRate) == "60");
        CHECK(options.Choose(Id::FrameRate, "90").changed && !options.Pending(Id::FrameRate));
        CHECK(game.values.frame_rate == 90 && Same(game.Saved(), {60, 90}));
        CHECK(options.Step(Id::FrameRate, 1).changed && options.Shown(Id::FrameRate) == "120");
        CHECK(options.Choose(Id::FrameRate, "30").changed && options.Pending(Id::FrameRate));
        CHECK(game.values.frame_rate == 60 && game.values.gameplay_frame_rate == 60 && Same(game.Saved(), {30, 60}));
    }
    for (const char* text : {"frame_rate=120\nfsr1 = 1\n", "frame_rate=30\nfsr1 = 1\n"}) {
        Session game("menu-legacy.ini", text);
        Options options(game.values);
        const fr::Config before = VideoCore(game.path);
        const std::string shown = options.Shown(Id::FrameRate);
        CHECK(shown == fr::Label(before) && shown.rfind("Custom (", 0) == 0);
        CHECK(ChoiceIndex(SettingOf(Id::FrameRate), shown) < 0 && game.values.frame_rate == before.presented);
        CHECK(ReadText(game.path) == text);
        // The first step from a Custom pair lands on 30 Original, never on Enhanced.
        CHECK(options.Step(Id::FrameRate, 1).changed && options.Shown(Id::FrameRate) == "30");
        CHECK(!options.Pending(Id::FrameRate) && game.values.frame_rate == 60 && Same(game.Saved(), {30, 60}));
        CHECK(ValueOf("fsr1", game.path) == "1");
    }
}

void TestPresentationOnlyMenu() {
    using namespace AlnOptions;
    Session game("tearaway.ini", "gameplay_frame_rate=60\nframe_rate=60\n");
    game.values.features = AlnSettings::VulkanPresentation;
    Options options(game.values);
    const Setting rate = SettingOf(Id::FrameRate, game.values);
    CHECK(std::string_view(rate.label) == fr::kPresentationLabel && rate.choices.size() == std::size(fr::kPresentationChoices));
    CHECK(options.Shown(Id::FrameRate) == "60");
    CHECK(options.Step(Id::FrameRate, -1).saved);
    CHECK(options.Shown(Id::FrameRate) == "30" && !options.RestartPending());
    CHECK(Same(game.Saved(), {60, 30}));
    CHECK(game.values.frame_rate == 30 && game.values.gameplay_frame_rate == 60);
    CHECK(!options.Choose(Id::SkipIntro, "1").changed && ValueOf("skip_intro", game.path).empty());
    CHECK(!Available(SettingOf(Id::AspectRatio), game.values) && !Available(SettingOf(Id::RenderResolution), game.values));
    CHECK(Available(SettingOf(Id::Upscaling), game.values) && Available(SettingOf(Id::AntiAliasing), game.values));
    game.values.features = 0;
    CHECK(SettingOf(Id::FrameRate, game.values).choices.size() == 2);
    CHECK(!options.Choose(Id::FrameRate, "120").changed && !options.Choose(Id::Upscaling, "1").changed);

    CHECK(!options.Choose(Id::RenderScale, "75").changed);
    game.values.features = AlnSettings::SceneScale | AlnSettings::VulkanPresentation;
    CHECK(!options.Choose(Id::RenderScale, "67").changed);
    CHECK(options.Choose(Id::RenderScale, "75").saved);
    CHECK(options.Pending(Id::RenderScale) && game.values.render_scale == 100);
    AlnSettings::Values restarted;
    CHECK(AlnSettings::Read(game.path, restarted) && restarted.render_scale == 75);
}

void TestTearawayOptions() {
    using namespace AlnOptions;
    Session game("tearaway-options.ini", "aspect_ratio=16:9\nwindow_width=1920\nwindow_height=1080\n");
    game.values.features = AlnSettings::TearawayDisplay | AlnSettings::SceneScale | AlnSettings::VulkanPresentation;
    Options options(game.values);
    const auto resolution = SettingOf(Id::RenderResolution, game.values);
    const auto rate = SettingOf(Id::TearawayGameplayRate, game.values);
    CHECK(!Available(rate, game.values) && !options.Choose(rate.id, "120").changed);
    game.values.features |= AlnSettings::TearawayFrameClock;
    CHECK(Available(rate, game.values) && options.Shown(rate.id) == "60");
    CHECK(!options.Choose(rate.id, "90").changed && options.Choose(rate.id, "120").saved);
    CHECK(options.Pending(rate.id) && game.values.tearaway_gameplay_rate == 60 &&
          aln_tearaway_gameplay_rate(game.path.c_str()) == 120);
    const aln::LauncherSettings settings(aln::PathFromUtf8(game.path));
    AlnRunSettings run{"CUSA00562 1.04", 1920, 1080, "native", "16:9", 120, 1};
    CHECK(aln::SettingsSummary(settings, nullptr, &run).find(
              "requested=120Hz active=120Hz presentation=60 render=1920x1080") != std::string::npos);
    run.tearaway_active_hz = 60;
    run.tearaway_timing_ready = 0;
    const auto fallback = aln::SettingsSummary(settings, nullptr, &run);
    CHECK(fallback.find("requested=120Hz active=60Hz") != std::string::npos &&
          fallback.find("samples=unavailable") != std::string::npos);
    CHECK(options.Shown(Id::FrameRate) == "60");
    AlnSettings::Values next;
    CHECK(AlnSettings::Read(game.path, next) && next.tearaway_gameplay_rate == 120);
    CHECK(options.Choose(rate.id, "60").saved && !options.Pending(rate.id));
    CHECK(fr::TearawayRate("144") == 60 && fr::TearawayRate("0") == 60);
    CHECK(Available(resolution, game.values) && resolution.choices.size() == 3);
    CHECK(ChoiceIndex(resolution, "native") == 0 && ChoiceIndex(resolution, "1440p") == 1 &&
          ChoiceIndex(resolution, "4K") == 2);
    CHECK(!options.Choose(Id::RenderResolution, "1800p").changed);
    CHECK(options.Choose(Id::RenderResolution, "4K").saved && options.Pending(Id::RenderResolution));
    CHECK(game.values.render_resolution == "native" && ValueOf("render_resolution", game.path) == "4K");
    AlnSettings::Values restarted;
    CHECK(AlnSettings::Read(game.path, restarted) && restarted.render_resolution == "4K");
    CHECK(options.Choose(Id::RenderResolution, "native").saved && !options.Pending(Id::RenderResolution));
    const auto aspect = SettingOf(Id::AspectRatio, game.values);
    CHECK(Available(aspect, game.values) && aspect.choices.size() == 2);
    CHECK(!options.Choose(Id::AspectRatio, "32:9").changed);
    const auto ultrawide = options.Choose(Id::AspectRatio, "21:9");
    CHECK(ultrawide.changed && ultrawide.saved && options.Pending(Id::AspectRatio));
    CHECK(game.values.aspect_ratio == "16:9" && ValueOf("aspect_ratio", game.path) == "21:9");
    CHECK(ValueOf("window_width", game.path) == "2520");
    const auto performance = options.Choose(Id::GpuPerformance, "1");
    CHECK(performance.changed && performance.saved && options.Pending(Id::GpuPerformance));
    CHECK(!game.values.gpu_write_through && ValueOf("gpu_write_through", game.path) == "1");
}

void TestTearawayControllerPrompts() {
    Session game("tearaway-prompts.ini", "controller_prompts=xbox\n");
    const std::string path = aln::Utf8(game.path);
    CHECK(aln_tearaway_pad_prompts_style(path.c_str()) == TEARAWAY_PAD_PROMPTS_AUTO);
    for (auto active : {TEARAWAY_PAD_PROMPTS_PLAYSTATION, TEARAWAY_PAD_PROMPTS_XBOX,
                        TEARAWAY_PAD_PROMPTS_KEYBOARD, TEARAWAY_PAD_PROMPTS_KEYBOARD_CAMERA}) {
        CHECK(tearaway_prompt_style(TEARAWAY_PAD_PROMPTS_AUTO, active) == active);
        CHECK(tearaway_prompt_style(TEARAWAY_PAD_PROMPTS_PLAYSTATION, active) == TEARAWAY_PAD_PROMPTS_PLAYSTATION);
        CHECK(tearaway_prompt_style(TEARAWAY_PAD_PROMPTS_XBOX, active) == TEARAWAY_PAD_PROMPTS_XBOX);
    }

    aln::LauncherSettings settings(game.path);
    settings.Set(aln::kTearawayControllerPromptsKey, aln::kPromptsXbox);
    CHECK(settings.Save());
    CHECK(aln_tearaway_pad_prompts_style(path.c_str()) == TEARAWAY_PAD_PROMPTS_XBOX);

    settings.Set(aln::kTearawayControllerPromptsKey, aln::kPromptsPlayStation);
    CHECK(settings.Save());
    CHECK(aln_tearaway_pad_prompts_style(path.c_str()) == TEARAWAY_PAD_PROMPTS_PLAYSTATION);

    settings.Set(aln::kTearawayControllerPromptsKey, aln::kPromptsAuto);
    CHECK(settings.Save());
    CHECK(aln_tearaway_pad_prompts_style(path.c_str()) == TEARAWAY_PAD_PROMPTS_AUTO);
    CHECK(ValueOf("controller_prompts", game.path) == "xbox");
}

#ifdef _WIN32
void TestDlssMenu() {
    using namespace AlnOptions;
    using AlnGraphics::Upscaler;
    for (const Choice& choice : kUpscaling) {
        const auto mode = AlnGraphics::ParseUpscaler(choice.value);
        CHECK(choice.label.ends_with(" (Experimental)") == AlnGraphics::UsesTemporalUpscaler(mode));
    }
    constexpr std::array modes{
        std::pair{"dlss", Upscaler::Dlss},
        std::pair{"dlss_balanced", Upscaler::DlssBalanced},
        std::pair{"dlss_performance", Upscaler::DlssPerformance},
        std::pair{"dlss_ultra_performance", Upscaler::DlssUltraPerformance},
    };
    Session game("dlss.ini", "upscaler=off\nrender_scale=75\n");
    Options options(game.values);

    for (const auto& [key, mode] : modes) {
        CHECK(AlnGraphics::UsesTemporalUpscaler(mode));
        CHECK(options.Choose(Id::Upscaling, key).saved);
        CHECK(options.Pending(Id::Upscaling) && game.values.upscaler == Upscaler::Off);
        CHECK(options.Shown(Id::Upscaling) == key && ValueOf("upscaler", game.path) == key);
        AlnSettings::Values restarted;
        CHECK(AlnSettings::Read(game.path, restarted) && restarted.upscaler == mode &&
              restarted.render_scale == 75);
        const aln::LauncherSettings launcher(game.path);
        CHECK(launcher.Get(aln::kUpscaleKey, "off") == key);
    }
    CHECK(options.Choose(Id::Upscaling, "fsr3").saved);
    CHECK(!options.Pending(Id::Upscaling) && game.values.upscaler == Upscaler::Fsr31);

    game.values.upscaler = Upscaler::DlssBalanced; // After restarting with DLSS selected.
    CHECK(!Available(SettingOf(Id::RenderScale), game.values));
    game.values.active_temporal_upscaler = Upscaler::DlssBalanced;
    CHECK(!Available(SettingOf(Id::Sharpening), game.values));
    game.values.active_temporal_upscaler = Upscaler::Fsr31;
    CHECK(Available(SettingOf(Id::Sharpening), game.values));
    CHECK(options.Choose(Id::Upscaling, "off").saved);
    CHECK(options.Pending(Id::Upscaling) && game.values.upscaler == Upscaler::DlssBalanced);
    CHECK(options.Choose(Id::Upscaling, "dlss_performance").saved);
    CHECK(options.Pending(Id::Upscaling) && game.values.upscaler == Upscaler::DlssBalanced);
    CHECK(options.Choose(Id::Upscaling, "dlss_balanced").saved);
    CHECK(!options.Pending(Id::Upscaling) && ValueOf("upscaler", game.path) == "dlss_balanced");

    game.values.features = AlnSettings::VulkanPresentation;
    for (const auto& choice : modes) {
        CHECK(ChoiceIndex(SettingOf(Id::Upscaling, game.values), choice.first) < 0);
    }
}
#endif

} // namespace

int main() {
    if (!PrepareRoot()) {
        std::puts("FAIL: could not create temporary fixture");
        return 1;
    }
    TestChoices();
    TestPresentation();
    TestOptionsRow();
    if (!g_failures) {
        TestFreshInstall();
        TestLauncherChoice();
        TestLegacyFiles();
        TestOptionsChoice();
        TestPresentationOnlyMenu();
        TestTearawayOptions();
        TestTearawayControllerPrompts();
#ifdef _WIN32
        TestDlssMenu();
#endif
    }
    CHECK(aln_test_temp_remove(&fixture, ALN_SOURCE_DIR));
    if (g_failures) {
        std::printf("%d of %d check(s) failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("frame rate tests passed (%d checks)\n", g_checks);
    return 0;
}
