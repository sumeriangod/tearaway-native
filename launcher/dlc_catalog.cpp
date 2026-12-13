#include "dlc_catalog.h"

#include <algorithm>
#include <array>

namespace aln {
namespace {

constexpr std::string_view kTearawayEuDlcPrefix = "EP9000-" TEARAWAY_TITLE_ID "_00-";
constexpr std::string_view kTearawayUsDlcPrefix = "UP9000-" TEARAWAY_US_TITLE_ID "_00-";

constexpr std::array<DlcProfile, kDlcCatalogCount + 3> kDlcCatalog = {{
    {"Weapons Supply Pack", kDlcTitleId, "EP9000-CUSA00062_00-ANALLWEAPONS0001", "ANALLWEAPONS0001", kDlcRequiredVersion, false},
    {"Lava Bullet Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANBULLETCOLOR001", "ANBULLETCOLOR001", kDlcRequiredVersion, false},
    {"Amaranth Bullet Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANBULLETCOLOR002", "ANBULLETCOLOR002", kDlcRequiredVersion, false},
    {"Topaz Bullet Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANBULLETCOLOR003", "ANBULLETCOLOR003", kDlcRequiredVersion, false},
    {"Bullet Colours Pack", kDlcTitleId, "EP9000-CUSA00062_00-ANBULLETCOLORPKG", "ANBULLETCOLORPKG", kDlcRequiredVersion, false},
    {"Conquerors Pack", kDlcTitleId, "EP9000-CUSA00062_00-CONQUERORSPACK00", "CONQUERORSPACK00", kDlcRequiredVersion, true},
    {"The Devastator", kDlcTitleId, "EP9000-CUSA00062_00-ANLASERGUN000001", "ANLASERGUN000001", kDlcRequiredVersion, false},
    {"BioSpecialist Veteran Hero", kDlcTitleId, "EP9000-CUSA00062_00-ANLEVEL15HEALER1", "ANLEVEL15HEALER1", kDlcRequiredVersion, false},
    {"Saboteur Veteran Hero", kDlcTitleId, "EP9000-CUSA00062_00-ANLEVEL15NINJA01", "ANLEVEL15NINJA01", kDlcRequiredVersion, false},
    {"Tank Veteran Hero", kDlcTitleId, "EP9000-CUSA00062_00-ANLEVEL15TANK001", "ANLEVEL15TANK001", kDlcRequiredVersion, false},
    {"The Collapser", kDlcTitleId, "EP9000-CUSA00062_00-ANSPHEREGUN00001", "ANSPHEREGUN00001", kDlcRequiredVersion, false},
    {"Veteran Heroes Pack", kDlcTitleId, "EP9000-CUSA00062_00-ANSTARTLEVEL0015", "ANSTARTLEVEL0015", kDlcRequiredVersion, false},
    {"Black Armour Paint Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANSUITPAINT00001", "ANSUITPAINT00001", kDlcRequiredVersion, false},
    {"Gold Armour Paint Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANSUITPAINT00002", "ANSUITPAINT00002", kDlcRequiredVersion, false},
    {"Chrome Armour Paint Colour", kDlcTitleId, "EP9000-CUSA00062_00-ANSUITPAINT00003", "ANSUITPAINT00003", kDlcRequiredVersion, false},
    {"Armour Paint Pack", kDlcTitleId, "EP9000-CUSA00062_00-ANSUITPAINTPKG01", "ANSUITPAINTPKG01", kDlcRequiredVersion, false},
    {"Survivors Pack", kDlcTitleId, "EP9000-CUSA00062_00-SURVIVORSPACK000", "SURVIVORSPACK000", kDlcRequiredVersion, true},
    {"Vortex Grenade", kDlcTitleId, "EP9000-CUSA00062_00-ANVORTEXGRENADE1", "ANVORTEXGRENADE1", kDlcRequiredVersion, false},
    {"Primary Weapon Hack", kDlcTitleId, "EP9000-CUSA00062_00-ANWEAPONHACK0001", "ANWEAPONHACK0001", kDlcRequiredVersion, false},
    {"Commando Voice", kDlcTitleId, "EP9000-CUSA00062_00-ANCOMMSMSGPACK01", "ANCOMMSMSGPACK01", kDlcRequiredVersion, false},
    {"DLC Season Pass", kDlcTitleId, "EP9000-CUSA00062_00-ANSEASONPASS0000", "ANSEASONPASS0000", kDlcRequiredVersion, true},
    {"Tearaways for the Holidays", kTearawayDlcTitleId, "UP9000-CUSA01607_00-HOLIDAYPACK00000",
     "HOLIDAYPACK00000", kTearawayFullDlcVersion, false},
    {"The Pop-Up Pack", kTearawayDlcTitleId, "UP9000-CUSA01607_00-POPUPPACK0000000",
     "POPUPPACK0000000", "1.00", false},
    {"The Torn-Away Pack", kTearawayDlcTitleId, "UP9000-CUSA01607_00-TORNAWAYPACK0000",
     "TORNAWAYPACK0000", "1.00", false},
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
    if ((title_id.empty() || title_id == kTearawayDlcTitleId) && content_id.starts_with(kTearawayEuDlcPrefix)) {
        return FindDlcByLabel(kTearawayDlcTitleId, content_id.substr(kTearawayEuDlcPrefix.size()));
    }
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

bool SupportsDlcPack(const DlcProfile& pack, std::string_view version) {
    return !pack.bundle && (version == pack.minimum_version ||
                            (IsTearawayTitle(pack.title_id) && version == kTearawayFullDlcVersion));
}

bool BuildSupportsDlc(std::string_view title_id, std::string_view version) {
    return std::ranges::any_of(DlcCatalog(title_id),
                               [version](const DlcProfile& pack) { return SupportsDlcPack(pack, version); });
}

std::string_view ExpectedDlcContentPrefix(std::string_view title_id, std::string_view source_title_id) {
    if (IsTearawayTitle(title_id) && source_title_id == kTearawayDlcSourceTitleId) {
        return kTearawayUsDlcPrefix;
    }
    if (title_id == kTearawayDlcTitleId && source_title_id == kTearawayDlcTitleId) {
        return kTearawayEuDlcPrefix;
    }
    return title_id == kDlcTitleId && source_title_id == kDlcTitleId ? kDlcContentPrefix : std::string_view{};
}

} // namespace aln
