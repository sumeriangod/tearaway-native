// Controller prompt style settings.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ALN_PROMPTS_PLAYSTATION = 0,
    ALN_PROMPTS_XBOX = 1,
};

#define ALN_PROMPTS_KEY "controller_prompts"
#define ALN_PROMPTS_PLAYSTATION_KEY "playstation"
#define ALN_PROMPTS_XBOX_KEY "xbox"
#define ALN_PROMPTS_DEFAULT_KEY ALN_PROMPTS_PLAYSTATION_KEY

const char *AlnPromptStyleKey(int style);
const char *AlnPromptStyleLabel(int style);
int AlnParsePromptStyle(const char *key, int *style);

// The style saved in the profile settings; PlayStation when the file has no usable value.
int aln_controller_prompts_style(const char *settings_file);

#ifdef __cplusplus
}
#endif
