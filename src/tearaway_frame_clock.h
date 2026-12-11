#ifndef TEARAWAY_FRAME_CLOCK_H
#define TEARAWAY_FRAME_CLOCK_H

#include "guest_hook.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Advance the animation timeline and return a bounded step for physics. */
float tearaway_advance_frame_clock(double *elapsed, float milliseconds);
size_t tearaway_frame_clock_stub_bytes(void);

/* A null stub checks support without changing the game. Both 1.04 regions use the same clock. */
int tearaway_frame_clock_setup(uint8_t *image, uint64_t size, uint64_t entry,
                              uint8_t *stub, size_t stub_size);

/* Called before the game or its renderer starts. Validation failure disables only timing diagnostics. */
int tearaway_timing_start(const uint8_t *image, uint64_t size, uint64_t entry, unsigned active_hz);
void tearaway_timing_flip(uint64_t now_ns);
/* A player mark snapshots the current window without consuming it. Times use the host monotonic clock. */
int tearaway_timing_report(uint64_t now_ns, int player_mark, char *line, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif
