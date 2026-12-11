#ifndef TEARAWAY_PAD_PROMPTS_H
#define TEARAWAY_PAD_PROMPTS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Xbox glyph preference for the controller assigned to player one. */
int runtime_pad_player_one_xbox(void);

typedef enum TearawayPadPromptStyle {
    TEARAWAY_PAD_PROMPTS_AUTO,
    TEARAWAY_PAD_PROMPTS_XBOX,
    TEARAWAY_PAD_PROMPTS_PLAYSTATION,
} TearawayPadPromptStyle;

TearawayPadPromptStyle aln_tearaway_pad_prompts_style(const char *settings_file);

static inline int tearaway_pad_prompts_use_xbox(TearawayPadPromptStyle style, int player_one_xbox) {
    return style == TEARAWAY_PAD_PROMPTS_XBOX ||
           (style == TEARAWAY_PAD_PROMPTS_AUTO && player_one_xbox);
}

size_t tearaway_pad_prompts_stub_bytes(void);
void tearaway_pad_prompts_install(uint8_t *image, uint64_t size, uint64_t entry,
                                  uint8_t *stubs, size_t stub_bytes, TearawayPadPromptStyle style);

#ifdef __cplusplus
}
#endif

#endif
