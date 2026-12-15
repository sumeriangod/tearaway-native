#include "controller_prompts.h"

#include <string.h>

const char *AlnPromptStyleKey(int style) {
    return style == ALN_PROMPTS_XBOX ? ALN_PROMPTS_XBOX_KEY : ALN_PROMPTS_PLAYSTATION_KEY;
}

const char *AlnPromptStyleLabel(int style) {
    return style == ALN_PROMPTS_XBOX ? "Xbox" : "PlayStation (Original)";
}

int AlnParsePromptStyle(const char *key, int *style) {
    if (!key) {
        return 0;
    }
    if (!strcmp(key, ALN_PROMPTS_PLAYSTATION_KEY)) {
        if (style) {
            *style = ALN_PROMPTS_PLAYSTATION;
        }
        return 1;
    }
    if (!strcmp(key, ALN_PROMPTS_XBOX_KEY)) {
        if (style) {
            *style = ALN_PROMPTS_XBOX;
        }
        return 1;
    }
    return 0;
}
