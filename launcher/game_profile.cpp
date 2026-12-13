#include "game_profile.h"

#include <string_view>

#include "../gpu/shim/aln_graphics.h"
#include "localization/ui_text.h"

namespace aln {
namespace {

constexpr PackageLayer kBase100Layers[] = {{"01.00", "01.00", false}};
// The verified EU complete package reports APP_VER 01.00 and VERSION 01.04.
constexpr PackageLayer kTearaway104Layers[] = {{"01.00", "01.04", false}};
constexpr PackageLayer kTearawayUs104Layers[] = {{"01.04", "01.00", false}};
constexpr const char* kTearaway100DataFiles[] = {
    "assets.psarc", "cache.psarc", "cache.1.psarc", "custom.psarc", "sce_module/libSceFace.prx",
    "sce_module/libSceHand.prx",
};
constexpr const char* kTearawayDataFiles[] = {
    "assets.psarc", "assets.2.psarc", "cache.psarc", "cache.1.psarc", "cache.2.psarc", "cache.1.2.psarc",
    "custom.psarc", "sce_module/libSceFace.prx", "sce_module/libSceHand.prx",
};
// Each version shares the same display and allocator sites across regions.
constexpr TearawayDisplaySites kTearaway104Display = {0x924eb8, 0x7c8e58, 0x908b48, 0x79cbfa, 0x96400000};
constexpr TearawayDisplaySites kTearaway100Display = {0x948ea8, 0x7edc48, 0x92db90, 0, 0x9ea00000};
constexpr PackageLayer kUpdate106Layers[] = {{"01.00", "01.00", false}, {"01.06", "01.00", true}};

constexpr const char* kEuropeDataFiles[] = {
    "audio.pck", "stream.dat", "video/intro.mp4", "video/loading.mp4", "video/splash.mp4", "video/title.mp4",
};

constexpr const char* kAsia100DataFiles[] = {
    "audio.pck",       "stream.dat",          "video/intro.mp4", "video/loading.mp4",
    "video/splash.mp4", "video/splash_SIE.mp4", "video/title.mp4",
};

// The display configuration's default size: mov dword [rdi+0x34], 1080 and mov dword [rdi+0x30], 1920. The engine sizes
// its frontbuffers and every render script's RENDER_RESOLUTION_X/Y from it.
// The game's startup functions (two identical copies, the same offsets in every build) set the size of the GPU heap that
// holds the render targets and textures: mov qword [rbp-0x78], 1 GiB. The heap's allocator returns a null block when it
// is full and the game never checks it, so a larger target needs a larger heap.
constexpr AlnResolutionSite kEurope100ResolutionSites[] = {
    {0x3bb, 4, {0x48, 0xc7, 0x45, 0x88}, 0x40000000, 0, 1},
    {0x47b, 4, {0x48, 0xc7, 0x45, 0x88}, 0x40000000, 0, 1},
    {0x1fa8da, 3, {0xc7, 0x47, 0x34}, 1080, 1, 0},
    {0x1fa8e1, 3, {0xc7, 0x47, 0x30}, 1920, 0, 0},
};
constexpr AlnResolutionSite kAsia100ResolutionSites[] = {
    {0x3bb, 4, {0x48, 0xc7, 0x45, 0x88}, 0x40000000, 0, 1},
    {0x47b, 4, {0x48, 0xc7, 0x45, 0x88}, 0x40000000, 0, 1},
    {0x1fb4ea, 3, {0xc7, 0x47, 0x34}, 1080, 1, 0},
    {0x1fb4f1, 3, {0xc7, 0x47, 0x30}, 1920, 0, 0},
};

constexpr AlnResolutionSite kEurope106ResolutionSites[] = {
    {0x3bb, 4, {0x48, 0xc7, 0x45, 0x88}, 0x40000000, 0, 1},
    {0x47b, 4, {0x48, 0xc7, 0x45, 0x88}, 0x40000000, 0, 1},
    {0x1fd98a, 3, {0xc7, 0x47, 0x34}, 1080, 1, 0},
    {0x1fd991, 3, {0xc7, 0x47, 0x30}, 1920, 0, 0},
};

constexpr AlnFrameRatePatch kEurope100FrameRate = {0x2507b0, {0x48, 0x8b, 0x47, 0x28}, {0x31, 0xc0, 0xc3, 0x90}};
constexpr AlnFrameRatePatch kEurope106FrameRate = {0x253f10, {0x48, 0x8b, 0x47, 0x28}, {0x31, 0xc0, 0xc3, 0x90}};
constexpr AlnFrameRatePatch kAsia100FrameRate = {0x2513c0, {0x48, 0x8b, 0x47, 0x28}, {0x31, 0xc0, 0xc3, 0x90}};

// The complete 1.06 package: base and 1.06 update in one gd package whose eboot.bin and game data are the official 1.06 ones.
constexpr PackageAlias kEurope106Aliases[] = {{"complete package", "gd", "01.00", "01.06"}};

constexpr GameBuild kGameBuilds[] = {
    {
        "CUSA00562",
        "EP9000-CUSA00562_00-TEARAWAYUNFOLDED",
        "1.04",
        "CUSA00562-1.04",
        "2c47c3cab8c6a8c390d0f1a5310e04b40ff7a6a7bd13bf42b32204bbdc7a299a",
        kTearawayDataFiles,
        "CUSA00562 1.04",
        "EUR",
        kTearaway104Layers,
        {},
        nullptr,
        {},
        &kTearaway104Display,
        true, // The 4x MSAA world target and single-sample HUD were verified on this build.
    },
    {
        "CUSA00562",
        "EP9000-CUSA00562_00-TEARAWAYUNFOLDED",
        "1.00",
        "CUSA00562-1.00",
        "08b5cf4fd330dcdf85c8f41c78dd3143cf6d94eb42a164cd4f4cf1328bf94ccc",
        kTearaway100DataFiles,
        "CUSA00562 1.00",
        "EUR",
        kBase100Layers,
        {},
        nullptr,
        {},
        &kTearaway100Display,
        true,
    },
    {
        "CUSA01607",
        "UP9000-CUSA01607_00-TEARAWAYUNFOLDED",
        "1.00",
        "CUSA01607-1.00",
        "08b5cf4fd330dcdf85c8f41c78dd3143cf6d94eb42a164cd4f4cf1328bf94ccc",
        kTearaway100DataFiles,
        "CUSA01607 1.00",
        "USA",
        kBase100Layers,
        {},
        nullptr,
        {},
        &kTearaway100Display,
        true,
    },
    {
        "CUSA01607",
        "UP9000-CUSA01607_00-TEARAWAYUNFOLDED",
        "1.04",
        "CUSA01607-1.04",
        "295f9516cf039a6e97de7bcf28dbf79148e7019572ed8547108be548bd08a37e",
        kTearawayDataFiles,
        "CUSA01607 1.04",
        "USA",
        kTearawayUs104Layers,
        {},
        nullptr,
        {},
        &kTearaway104Display,
        true,
    },
    {
        "CUSA00062",
        "EP9000-CUSA00062_00-ALIENATIONGAMEEU",
        "1.00",
        "CUSA00062-1.00",
        "f5f41f870db752add56920c5538441bc3750b1442f69c1de3895ee282887d855",
        kEuropeDataFiles,
        "CUSA00062 1.00",
        "EUR",
        kBase100Layers,
        kEurope100ResolutionSites,
        &kEurope100FrameRate,
    },
    {
        "CUSA00062",
        "EP9000-CUSA00062_00-ALIENATIONGAMEEU",
        "1.06",
        "CUSA00062-1.06",
        "c65c18865691d7288055cae70af983aa86898d59936976ef12f5eb033eda7243",
        kEuropeDataFiles,
        "CUSA00062 1.06",
        "EUR",
        kUpdate106Layers,
        kEurope106ResolutionSites,
        &kEurope106FrameRate,
        kEurope106Aliases,
    },
    {
        "CUSA04430",
        "HP9000-CUSA04430_00-ALIENATIONGAMEKR",
        "1.00",
        "CUSA04430-1.00",
        "11928457792fdba30aee3ceb9f5fb300bac720d0f3c1774825a8380a2dc9b72e",
        kAsia100DataFiles,
        "CUSA04430 1.00",
        "ASIA/KR",
        kBase100Layers,
        kAsia100ResolutionSites,
        &kAsia100FrameRate,
    },
};

bool SameLayer(const PackageLayer& a, const PackageLayer& b) {
    return std::string_view(a.app_ver) == b.app_ver && std::string_view(a.sfo_version) == b.sfo_version &&
           a.update == b.update;
}

// PS4 metadata is "NN.NN"; the launcher shows "N.NN".
std::string DisplayVersion(std::string_view version) {
    size_t first = 0;
    while (first + 1 < version.size() && version[first] == '0' && version[first + 1] != '.') {
        ++first;
    }
    return std::string(version.substr(first));
}

} // namespace

std::span<const GameBuild> SupportedBuilds() {
    return kGameBuilds;
}

std::span<const GameBuild> TearawayBuilds() {
    static_assert(IsTearawayTitle(kGameBuilds[0].title_id) && IsTearawayTitle(kGameBuilds[1].title_id) &&
                  IsTearawayTitle(kGameBuilds[2].title_id) && IsTearawayTitle(kGameBuilds[3].title_id) &&
                  !IsTearawayTitle(kGameBuilds[4].title_id));
    return std::span(kGameBuilds).first(4);
}

const PackageLayer& FinishedLayer(const GameBuild& build) {
    return build.layers.back();
}

std::string BuildMetadataText(const GameBuild& build, const PackageAlias* alias) {
    const PackageLayer& finished = FinishedLayer(build);
    const char* app_ver = alias ? alias->app_ver : finished.app_ver;
    const char* sfo_version = alias ? alias->sfo_version : finished.sfo_version;
    return "APP_VER " + DisplayVersion(app_ver) + " \xC2\xB7 VERSION " + DisplayVersion(sfo_version);
}

std::string BuildDisplayName(const GameBuild& build) {
    return std::string(build.label) + " \xC2\xB7 " + build.region;
}

const GameBuild* BaseBuildOf(const GameBuild& build, std::span<const GameBuild> builds) {
    if (build.layers.size() < 2) {
        return nullptr;
    }
    for (const GameBuild& candidate : builds) {
        if (std::string_view(candidate.title_id) == build.title_id && candidate.layers.size() == 1 &&
            SameLayer(candidate.layers.front(), build.layers.front())) {
            return &candidate;
        }
    }
    return nullptr;
}

const char* RenderResolutionName(const GameBuild* build, const AlnResolution& resolution) {
    if (!build || build->tearaway_display) {
        for (const auto& preset : AlnGraphics::TearawayRenderResolutions) {
            if (preset.value == resolution.key) return preset.label.data();
        }
        return nullptr;
    }
    return !build->resolution_sites.empty() || resolution.key == AlnGraphics::NativeResolutionKey
               ? resolution.name : nullptr;
}

bool SupportsAspectRatio(const GameBuild* build, const AlnAspectRatio& aspect) {
    const std::string_view key = aspect.key;
    if (!build || build->tearaway_display) return key == "16:9" || key == "21:9";
    return !build->resolution_sites.empty() || key == "16:9";
}

std::string SupportedBuildsText() {
    const std::span<const GameBuild> builds = TearawayBuilds();
    std::string text;
    for (size_t i = 0; i < builds.size(); ++i) {
        if (i > 0) {
            text += i + 1 == builds.size() ? Tr(" and ") : ", ";
        }
        text += BuildDisplayName(builds[i]);
    }
    return text;
}

} // namespace aln
