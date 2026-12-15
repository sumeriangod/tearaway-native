#ifndef TEARAWAY_PAD_PROMPTS_H
#define TEARAWAY_PAD_PROMPTS_H

#include <stddef.h>
#include <stdint.h>
#include "aln_keys.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Xbox glyph preference for the controller assigned to player one. */
int runtime_pad_player_one_xbox(void);

typedef enum TearawayPadPromptStyle {
    TEARAWAY_PAD_PROMPTS_AUTO,
    TEARAWAY_PAD_PROMPTS_XBOX,
    TEARAWAY_PAD_PROMPTS_PLAYSTATION,
    /* Runtime variants of Auto, never written to the settings file. */
    TEARAWAY_PAD_PROMPTS_KEYBOARD,
    TEARAWAY_PAD_PROMPTS_KEYBOARD_CAMERA,
} TearawayPadPromptStyle;

TearawayPadPromptStyle aln_tearaway_pad_prompts_style(const char *settings_file);

/* SDL window thread reports new activity. The game reads the choice once per text run. */
void runtime_pad_prompt_controller(uint32_t joystick_id);
void runtime_pad_prompt_keyboard(int scancode);
void runtime_pad_prompt_mouse(void);
void runtime_pad_prompt_camera(int enabled);
TearawayPadPromptStyle runtime_pad_auto_prompts(void);
const AlnKeyMap *runtime_pad_prompt_bindings(void);

static inline TearawayPadPromptStyle tearaway_prompt_style(TearawayPadPromptStyle style,
                                                          TearawayPadPromptStyle active) {
    return style == TEARAWAY_PAD_PROMPTS_AUTO ? active : style;
}

size_t tearaway_pad_prompts_stub_bytes(void);
void tearaway_pad_prompts_install(uint8_t *image, uint64_t size, uint64_t entry,
                                  uint8_t *stubs, size_t stub_bytes, TearawayPadPromptStyle style);

#ifdef __cplusplus
}
#endif

#endif
