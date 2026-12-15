#ifndef TEARAWAY_KEY_GLYPHS_H
#define TEARAWAY_KEY_GLYPHS_H

#include "aln_keys.h"
#include <stdint.h>

/* Closed outlines in the game's move/line format. One extra keycap for the
 * left mouse button, which only acts as Cross in camera mode. */
enum { TEARAWAY_KEY_PATH_WORDS = 1024 };

typedef struct {
    /* A directional prompt can contain four individually remapped keycaps. */
    int32_t path[4 * TEARAWAY_KEY_PATH_WORDS];
    size_t count;
} TearawayKeyGlyph;

enum {
    TEARAWAY_LEFT_STICK = ALN_KEY_FIRST_HOTKEY,
    TEARAWAY_RIGHT_STICK,
    TEARAWAY_DPAD,
    TEARAWAY_KEY_GLYPH_COUNT
};

typedef struct {
    TearawayKeyGlyph keys[TEARAWAY_KEY_GLYPH_COUNT];
    TearawayKeyGlyph camera_cross;
} TearawayKeyGlyphs;

void tearaway_build_key_glyphs(TearawayKeyGlyphs *out, const AlnKeyMap *bindings);

#endif
