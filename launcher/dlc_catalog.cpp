#include "dlc_catalog.h"

#include <algorithm>
#include <array>

namespace aln {
namespace {

constexpr std::array<DlcProfile, kDlcCatalogCount + 3> kDlcCatalog = {{
    {"ALIENATION Weapons Supply Pack", kDlcTitleId, "EP9000-CUSA00062_00-ANALLWEAPONS0001", "ANALLWEAPONS0001", kDlcRequiredVersion, false},
    {"ALIENATION Lava Bullet Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANBULLETCOLOR001", "ANBULLETCOLOR001", kDlcRequiredVersion, false},
    {"ALIENATION Amaranth Bullet Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANBULLETCOLOR002", "ANBULLETCOLOR002", kDlcRequiredVersion, false},
    {"ALIENATION Topaz Bullet Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANBULLETCOLOR003", "ANBULLETCOLOR003", kDlcRequiredVersion, false},
    {"ALIENATION Bullet Colours Pack", kDlcTitleId, "EP9000-CUSA00062_00-ANBULLETCOLORPKG", "ANBULLETCOLORPKG", kDlcRequiredVersion, false},
    {"ALIENATION Conquerors Pack", kDlcTitleId, "EP9000-CUSA00062_00-CONQUERORSPACK00", "CONQUERORSPACK00", kDlcRequiredVersion, true},
    {"ALIENATION The Devastator", kDlcTitleId, "EP9000-CUSA00062_00-ANLASERGUN000001", "ANLASERGUN000001", kDlcRequiredVersion, false},
    {"ALIENATION BioSpecialist Veteran Hero", kDlcTitleId, "EP9000-CUSA00062_00-ANLEVEL15HEALER1", "ANLEVEL15HEALER1", kDlcRequiredVersion, false},
    {"ALIENATION Saboteur Veteran Hero", kDlcTitleId, "EP9000-CUSA00062_00-ANLEVEL15NINJA01", "ANLEVEL15NINJA01", kDlcRequiredVersion, false},
    {"ALIENATION Tank Veteran Hero", kDlcTitleId, "EP9000-CUSA00062_00-ANLEVEL15TANK001", "ANLEVEL15TANK001", kDlcRequiredVersion, false},
    {"ALIENATION The Collapser", kDlcTitleId, "EP9000-CUSA00062_00-ANSPHEREGUN00001", "ANSPHEREGUN00001", kDlcRequiredVersion, false},
    {"ALIENATION Veteran Heroes Pack", kDlcTitleId, "EP9000-CUSA00062_00-ANSTARTLEVEL0015", "ANSTARTLEVEL0015", kDlcRequiredVersion, false},
    {"ALIENATION Black Armour Paint Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANSUITPAINT00001", "ANSUITPAINT00001", kDlcRequiredVersion, false},
    {"ALIENATION Gold Armour Paint Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANSUITPAINT00002", "ANSUITPAINT00002", kDlcRequiredVersion, false},
    {"ALIENATION Chrome Armour Paint Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANSUITPAINT00003", "ANSUITPAINT00003", kDlcRequiredVersion, false},
    {"ALIENATION Armour Paint Pack", kDlcTitleId, "EP9000-CUSA00062_00-ANSUITPAINTPKG01", "ANSUITPAINTPKG01", kDlcRequiredVersion, false},
    {"ALIENATION Survivors Pack", kDlcTitleId, "EP9000-CUSA00062_00-SURVIVORSPACK000", "SURVIVORSPACK000", kDlcRequiredVersion, true},
    {"ALIENATION Vortex Grenade", kDlcTitleId, "EP9000-CUSA00062_00-ANVORTEXGRENADE1", "ANVORTEXGRENADE1", kDlcRequiredVersion, false},
    {"ALIENATION Primary Weapon Hack", kDlcTitleId, "EP9000-CUSA00062_00-ANWEAPONHACK0001", "ANWEAPONHACK0001", kDlcRequiredVersion, false},
    {"ALIENATION Commando Voice", kDlcTitleId, "EP9000-CUSA00062_00-ANCOMMSMSGPACK01", "ANCOMMSMSGPACK01", kDlcRequiredVersion, false},
    {"ALIENATION DLC Season Pass", kDlcTitleId, "EP9000-CUSA00062_00-ANSEASONPASS0000", "ANSEASONPASS0000", kDlcRequiredVersion, true},
    {"Tearaways for the Holidays", kTearawayDlcTitleId, "UP9000-CUSA01607_00-HOLIDAYPACK00000",
     "HOLIDAYPACK00000", kTearawayDlcRequiredVersion, false},
    {"The Pop-Up Pack", kTearawayDlcTitleId, "UP9000-CUSA01607_00-POPUPPACK0000000",
     "POPUPPACK0000000", kTearawayDlcRequiredVersion, false},
    {"The Torn-Away Pack", kTearawayDlcTitleId, "UP9000-CUSA01607_00-TORNAWAYPACK0000",
     "TORNAWAYPACK0000", kTearawayDlcRequiredVersion, false},
}};

static_assert(std::count_if(kDlcCatalog.begin(), kDlcCatalog.end(), [](const DlcProfile& p) { return p.bundle; }) ==
              kDlcBundleCount);

} // namespace

std::span<const DlcProfile> DlcCatalog(std::string_view title_id) {
    const std::span<const DlcProfile> catalog{kDlcCatalog};
    if (IsTearawayTitle(title_id)) {
        return catalog.subspan(kDlcCatalogCount);
    }
    return title_id == kDlcTitleId ? catalog.first(kDlcCatalogCount) : std::span<const DlcProfile>{};
}

const DlcProfile* FindDlcByContentId(std::string_view content_id, std::string_view title_id) {
    const auto catalog = title_id.empty() ? std::span<const DlcProfile>{kDlcCatalog} : DlcCatalog(title_id);
    for (const DlcProfile& profile : catalog) {
        if (content_id == profile.content_id) {
            return &profile;
        }
    }
    return nullptr;
}

const DlcProfile* FindDlcByLabel(std::string_view title_id, std::string_view label) {
    for (const DlcProfile& profile : DlcCatalog(title_id)) {
        if (label == profile.label) {
            return &profile;
        }
    }
    return nullptr;
}

bool IsDlcBundle(std::string_view content_id) {
    const DlcProfile* profile = FindDlcByContentId(content_id);
    return profile && profile->bundle;
}

bool IsSafeTitleId(std::string_view title_id) {
    return title_id.size() == 9 && title_id.substr(0, 4) == "CUSA" &&
           std::all_of(title_id.begin() + 4, title_id.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
}

bool IsSafeEntitlementLabel(std::string_view label) {
    return label.size() == 16 && std::all_of(label.begin(), label.end(), [](unsigned char c) {
               return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
           });
}

bool TitleHasCatalogDlc(std::string_view title_id) {
    return !DlcCatalog(title_id).empty();
}

bool BuildSupportsDlc(std::string_view title_id, std::string_view version) {
    const auto catalog = DlcCatalog(title_id);
    return !catalog.empty() && version == catalog.front().minimum_version;
}

std::string_view ExpectedDlcContentPrefix(std::string_view title_id) {
    const auto catalog = DlcCatalog(title_id);
    return catalog.empty() ? std::string_view{} : std::string_view(catalog.front().content_id).substr(0, 20);
}

} // namespace aln
