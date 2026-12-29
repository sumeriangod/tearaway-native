#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Chapter IDs use the game's territory and level numbers (territory * 100 + level). */
void tear_track_chapter_loads(void);
uint32_t tear_active_chapter(void);
uint64_t tear_monolith_load_hint_ns(void);

#ifdef __cplusplus
}
#endif
