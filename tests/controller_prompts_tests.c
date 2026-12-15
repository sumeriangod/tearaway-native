#include "controller_prompts.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition)                                                                                              \
    do {                                                                                                              \
        if (!(condition)) {                                                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                                     \
            ++failures;                                                                                               \
        }                                                                                                             \
    } while (0)

static int SameText(const char *a, const char *b) {
    return a && b && !strcmp(a, b);
}

static int Contains(const char *value, const char *needle) {
    return value && needle && strstr(value, needle) != NULL;
}

int main(void) {
    int style = -1;
    CHECK(AlnParsePromptStyle("playstation", &style) && style == ALN_PROMPTS_PLAYSTATION);
    CHECK(AlnParsePromptStyle("xbox", &style) && style == ALN_PROMPTS_XBOX);
    CHECK(!AlnParsePromptStyle("", &style));
    CHECK(!AlnParsePromptStyle("PlayStation", &style));
    CHECK(SameText(AlnPromptStyleKey(ALN_PROMPTS_PLAYSTATION), "playstation"));
    CHECK(SameText(AlnPromptStyleKey(ALN_PROMPTS_XBOX), "xbox"));
    CHECK(Contains(AlnPromptStyleLabel(ALN_PROMPTS_PLAYSTATION), "PlayStation"));
    CHECK(Contains(AlnPromptStyleLabel(ALN_PROMPTS_XBOX), "Xbox"));

    CHECK(!AlnParsePromptStyle(NULL, &style));
    CHECK(AlnParsePromptStyle("xbox", NULL));
    CHECK(AlnParsePromptStyle("playstation", NULL));
    CHECK(!AlnParsePromptStyle("auto", &style));  // handled by the Tearaway settings layer

    if (failures) {
        fprintf(stderr, "%d controller prompt check(s) failed\n", failures);
        return 1;
    }
    puts("controller prompt checks passed");
    return 0;
}
