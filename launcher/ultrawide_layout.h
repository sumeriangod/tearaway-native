// True Ultrawide menu backgrounds: the full-width decorative boxes of menu_layout (the menu backdrop "Background" and
// the "Bar_Background" and "Bottom_Bar" bars, ±1.78 in HUD units) are widened horizontally to the HUD's real half
// width. Foreground boxes and every vertical value keep their retail places. Menu_Title's and Menu_Country_Ranking's
// Background boxes carry the title video and the world-map art and are never changed.
#pragma once

#include <stddef.h>

#ifdef __cplusplus
#include <cstdint>
#include <string>
#include <vector>

namespace aln {

// Only block identities. The menu layout itself is read from the installed archive.
struct MenuLayoutBlock {
    const char *build;
    uint64_t offset;
    uint32_t original_zsize, original_dsize, original_crc32, block_units;
    static constexpr uint32_t payload_offset = 0x30;
};

inline constexpr MenuLayoutBlock kMenuLayouts[] = {
    {"CUSA00062-1.00", 0x475a5580, 16573u, 301868u, 0xd6dfdefau, 260u},
    {"CUSA04430-1.00", 0x488f3c80, 17276u, 319328u, 0xb153cfcfu, 271u},
    {"CUSA00062-1.06", 0x4931f480, 19825u, 369401u, 0x16274735u, 311u},
};

const MenuLayoutBlock *FindMenuLayout(const char *build);

struct UltrawideLayoutCount {
    int backdrops = 0;
    int bars = 0;
};

// Rewrites the inflated menu_layout payload (its Lua source from `source_offset`) for a HUD of half width `half_width`:
// the left and right of each matching box become ±half_width; top and bottom are never touched. The payload keeps its
// length: line indentation is dropped and the end padded with spaces. False, with the payload unchanged, when no box
// matches or the text would not fit.
bool WidenMenuLayout(std::vector<unsigned char> &payload, size_t source_offset, double half_width,
                     UltrawideLayoutCount &count, std::string &error);

} // namespace aln

extern "C" {
#endif

// Returns 1 when installed, 0 for standard aspect ratios and -1 on failure.
int aln_ultrawide_layout_install(const char *app0, const char *build_key, int width, int height,
                                 char *detail, size_t detail_size);

#ifdef __cplusplus
}
#endif
