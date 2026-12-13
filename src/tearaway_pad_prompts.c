#include "tearaway_pad_prompts.h"
#include "guest_hook.h"
#include "runtime.h"

#include <string.h>

/* Original, monochrome button glyphs in the outline font's coordinate system (100 units per grid
 * step). Each closed path starts at MOVE. The letter cutouts wind opposite to the button. */
#define MOVE(x, y) 0, (x)*100, (y)*100
#define LINE(x, y) 1, (x)*100, (y)*100
#define FACE \
    MOVE(28,-3), LINE(16,0), LINE(8,8), LINE(5,20), LINE(8,32), LINE(16,40), \
    LINE(28,43), LINE(40,40), LINE(48,32), LINE(51,20), LINE(48,8), LINE(40,0), LINE(28,-3)
#define BADGE(right, top) \
    MOVE(10,0), LINE(4,6), LINE(4,(top)-6), LINE(10,top), LINE((right)-6,top), \
    LINE(right,(top)-6), LINE(right,6), LINE((right)-6,0), LINE(10,0)
#define L \
    MOVE(13,9), LINE(26,9), LINE(26,14), LINE(18,14), LINE(18,29), LINE(13,29), LINE(13,9)
#define R \
    MOVE(13,9), LINE(18,9), LINE(18,16), LINE(20,16), LINE(24,9), LINE(30,9), LINE(25,17), \
    LINE(28,20), LINE(28,25), LINE(24,29), LINE(13,29), LINE(13,9), \
    MOVE(18,21), LINE(18,24), LINE(23,24), LINE(23,21), LINE(18,21)
#define T \
    MOVE(36,9), LINE(41,9), LINE(41,24), LINE(47,24), LINE(47,29), LINE(30,29), LINE(30,24), \
    LINE(36,24), LINE(36,9)
#define B(x, y) \
    MOVE((x),(y)), LINE((x)+12,(y)), LINE((x)+16,(y)+4), LINE((x)+16,(y)+9), \
    LINE((x)+13,(y)+12), LINE((x)+15,(y)+15), LINE((x)+15,(y)+20), LINE((x)+11,(y)+23), \
    LINE((x),(y)+23), LINE((x),(y)), \
    MOVE((x)+5,(y)+14), LINE((x)+5,(y)+18), LINE((x)+10,(y)+18), LINE((x)+10,(y)+14), \
    LINE((x)+5,(y)+14), \
    MOVE((x)+5,(y)+5), LINE((x)+5,(y)+9), LINE((x)+11,(y)+9), LINE((x)+11,(y)+5), LINE((x)+5,(y)+5)
#define S \
    MOVE(31,9), LINE(44,9), LINE(48,13), LINE(48,18), LINE(44,22), LINE(36,22), LINE(36,25), \
    LINE(47,25), LINE(47,29), LINE(35,29), LINE(31,25), LINE(31,20), LINE(35,17), LINE(43,17), \
    LINE(43,14), LINE(31,14), LINE(31,9)
#define CUTOUT(x1, y1, x2, y2) \
    MOVE(x1,y1), LINE(x2,y1), LINE(x2,y2), LINE(x1,y2), LINE(x1,y1)

static const int32_t face_a[] = {
    FACE, MOVE(16,8), LINE(22,8), LINE(24,13), LINE(32,13), LINE(34,8), LINE(40,8),
    LINE(31,33), LINE(25,33), LINE(16,8),
    MOVE(26,18), LINE(28,26), LINE(30,18), LINE(26,18),
};
static const int32_t face_b[] = {FACE, B(20,9)};
static const int32_t face_x[] = {
    FACE, MOVE(15,8), LINE(22,8), LINE(28,17), LINE(34,8), LINE(41,8), LINE(32,21),
    LINE(40,33), LINE(33,33), LINE(28,25), LINE(23,33), LINE(16,33), LINE(24,21), LINE(15,8),
};
static const int32_t face_y[] = {
    FACE, MOVE(25,8), LINE(31,8), LINE(31,19), LINE(41,33), LINE(34,33), LINE(28,24),
    LINE(22,33), LINE(15,33), LINE(25,19), LINE(25,8),
};
static const int32_t button_lb[] = {BADGE(59,38), L, B(32,8)};
static const int32_t button_lt[] = {BADGE(55,38), L, T};
static const int32_t button_ls[] = {BADGE(59,38), L, S};
static const int32_t button_rb[] = {BADGE(59,38), R, B(34,8)};
static const int32_t button_rt[] = {BADGE(55,38), R, T};
static const int32_t button_rs[] = {BADGE(59,38), R, S};
static const int32_t button_menu[] = {
    BADGE(72,40), CUTOUT(21,9,55,14), CUTOUT(21,18,55,23), CUTOUT(21,27,55,32),
};
static const int32_t button_view[] = {
    BADGE(82,40), MOVE(30,9), LINE(61,9), LINE(61,25), LINE(52,25), LINE(52,31),
    LINE(21,31), LINE(21,15), LINE(30,15), LINE(30,9),
    MOVE(26,20), LINE(26,27), LINE(47,27), LINE(47,25), LINE(30,25), LINE(30,20), LINE(26,20),
    MOVE(35,13), LINE(35,21), LINE(56,21), LINE(56,13), LINE(35,13),
};

enum { XBOX_GLYPH_BASE = 0xf400 };
static const struct {
    uint16_t original;
    const int32_t *outline;
    size_t count;
} glyphs[] = {
#define GLYPH(character, path) {character, path, sizeof(path)/sizeof(*path)}
    GLYPH(0xe130, button_lb), GLYPH(0xe131, button_lt), GLYPH(0xe132, button_ls),
    GLYPH(0xe133, button_rb), GLYPH(0xe134, button_rt), GLYPH(0xe135, button_rs),
    GLYPH(0xe137, button_menu), GLYPH(0xe140, button_view),
    GLYPH(0xe167, face_y), GLYPH(0xe169, face_b), GLYPH(0xe16a, button_view),
    GLYPH(0xe16b, face_x), GLYPH(0xe16c, face_a), GLYPH(0xe16d, button_menu),
    GLYPH(0xe16f, face_a),
#undef GLYPH
};
enum { GLYPH_COUNT = sizeof(glyphs)/sizeof(*glyphs) };

typedef struct { void *data; uint64_t count; } GuestVector;
typedef void (ABI *DecodeOutline)(const int32_t *, const int32_t *, GuestVector *, GuestVector *);
static DecodeOutline decode_outline;
static TearawayPadPromptStyle prompt_style;
static _Thread_local int xbox_for_text;

static ABI void begin_text(GuestRegs *regs) {
    (void)regs;
    xbox_for_text = tearaway_pad_prompts_use_xbox(prompt_style, runtime_pad_player_one_xbox());
}

static ABI void select_glyph(GuestRegs *regs) {
    const uint16_t code = (uint16_t)regs->rax;
    if (!xbox_for_text || code < 0xe130 || code > 0xe16f) return;
    for (size_t i = 0; i < GLYPH_COUNT; ++i) {
        if (glyphs[i].original != code) continue;
        regs->rax = XBOX_GLYPH_BASE + i;
        return;
    }
}

static ABI void original_advance(GuestRegs *regs) {
    const unsigned index = (uint16_t)regs->rsi - XBOX_GLYPH_BASE;
    if (index < GLYPH_COUNT) regs->rsi = glyphs[index].original;
}

static ABI void xbox_outline(GuestRegs *regs) {
    const unsigned index = (uint16_t)regs->rsi - XBOX_GLYPH_BASE;
    if (index >= GLYPH_COUNT) return;
    GuestVector *points = (GuestVector *)(uintptr_t)regs->rdx;
    GuestVector *contours = (GuestVector *)(uintptr_t)regs->rcx;
    const int32_t *outline = glyphs[index].outline;
    decode_outline(outline, outline + glyphs[index].count, points, contours);
    regs->rax = points->count && contours->count;
    regs->skip = 1;
}

enum { HOOK_COUNT = 5 };
typedef struct {
    GuestImageId image;
    uint32_t decoder;
    uint8_t decoder_start[20];
    GuestHook hooks[HOOK_COUNT];
} PadPromptSites;

/* Each version shares the same text renderer between EU and USA. Prepare and draw use the Xbox
 * outline cache key, while the advance hook keeps the original character spacing. */
static const PadPromptSites sites[] = {
    {
        {0xf5c050, 0x636650}, 0x242eb0,
        {0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x81,0xec,0xb8,0x00,0x00,0x00},
        {
            {"text builder", 0x55cd90, 6, {0x55,0x48,0x89,0xe5,0x41,0x57}, begin_text},
            {"prepare glyph", 0x55cf4b, 5, {0x89,0xc1,0x83,0xc9,0x20}, select_glyph},
            {"draw glyph", 0x55c50a, 8, {0x66,0x41,0x89,0xc6,0x41,0x0f,0xb7,0xc6}, select_glyph},
            {"advance width", 0x243440, 7, {0x48,0x8b,0x07,0xc5,0xf8,0x57,0xc0}, original_advance},
            {"build outline", 0x55c098, 5, {0xe8,0x33,0x73,0xce,0xff}, xbox_outline},
        },
    },
    {
        {0xf4c050, 0x628450}, 0x23cea0,
        {0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x81,0xec,0xd8,0x00,0x00,0x00},
        {
            {"text builder", 0x54e110, 6, {0x55,0x48,0x89,0xe5,0x41,0x57}, begin_text},
            {"prepare glyph", 0x54e29b, 5, {0x89,0xc1,0x83,0xc9,0x20}, select_glyph},
            {"draw glyph", 0x54d84a, 8, {0x44,0x0f,0xb7,0xf0,0x41,0x83,0xfe,0x20}, select_glyph},
            {"advance width", 0x23d490, 7, {0x48,0x8b,0x07,0xc5,0xf8,0x57,0xc0}, original_advance},
            {"build outline", 0x54d402, 5, {0xe8,0x19,0x00,0xcf,0xff}, xbox_outline},
        },
    },
};

static const PadPromptSites *find_sites(uint64_t size, uint64_t entry) {
    for (size_t i = 0; i < sizeof(sites)/sizeof(*sites); ++i) {
        if (sites[i].image.size == size && sites[i].image.entry == entry) return &sites[i];
    }
    return NULL;
}

size_t tearaway_pad_prompts_stub_bytes(void) { return HOOK_COUNT * guest_hook_stub_size(); }

void tearaway_pad_prompts_install(uint8_t *image, uint64_t size, uint64_t entry,
                                  uint8_t *stubs, size_t stub_bytes, TearawayPadPromptStyle style) {
    const PadPromptSites *build = find_sites(size, entry);
    if (!build || memcmp(image + build->decoder, build->decoder_start, sizeof(build->decoder_start))) {
        puts("Controller prompts: unsupported text renderer");
        return;
    }
    size_t bad;
    const GuestHookStatus status = guest_hooks_install(image, size, entry, &build->image, build->hooks, HOOK_COUNT,
                                                        stubs, stub_bytes, &bad);
    if (status != GUEST_HOOK_OK) {
        printf("Controller prompts: %s (%s)\n", guest_hook_status_text(status), build->hooks[bad].name);
        return;
    }
    decode_outline = (DecodeOutline)(image + build->decoder);
    prompt_style = style;
    const char *name = "Auto";
    if (style == TEARAWAY_PAD_PROMPTS_XBOX) name = "Xbox";
    if (style == TEARAWAY_PAD_PROMPTS_PLAYSTATION) name = "PlayStation";
    printf("Controller prompts: %s\n", name);
}
