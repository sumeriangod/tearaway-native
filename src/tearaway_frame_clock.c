#include "tearaway_frame_clock.h"

#include <stdatomic.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static const GuestImageId id = {0xf4c050, 0x628450};
static float *game_step;
/* One renderer writes the clock. Texture selection can also run on another thread. */
static _Atomic double texture_seconds;
static _Atomic float last_input_ms;

static int valid_frame_ms(float ms) { return ms > 0.0f && ms < 250.0f; }

float tearaway_advance_frame_clock(double *elapsed, float milliseconds) {
    /* A suspended window or a loading stall must not become one large physics step. */
    if (!valid_frame_ms(milliseconds)) {
        *elapsed += 1.0 / 60.0;
        return 1.0f / 60.0f;
    }
    *elapsed += milliseconds * 0.001;
    const float seconds = milliseconds * 0.001f;
    if (seconds < 1.0f / 480.0f) return 1.0f / 480.0f;
    if (seconds > 1.0f / 30.0f) return 1.0f / 30.0f;
    return seconds;
}

static void GUEST_HOOK_ABI sample_frame(GuestRegs *regs) {
    float milliseconds;
    memcpy(&milliseconds, regs->xmm[1], sizeof(milliseconds));
    double elapsed = atomic_load_explicit(&texture_seconds, memory_order_relaxed);
    *game_step = tearaway_advance_frame_clock(&elapsed, milliseconds);
    atomic_store_explicit(&texture_seconds, elapsed, memory_order_relaxed);
    atomic_store_explicit(&last_input_ms, milliseconds, memory_order_relaxed);
}

static void GUEST_HOOK_ABI animated_texture_time(GuestRegs *regs) {
    /* The original is frame count times the latest step. Its phase jumps when the step changes. */
    const double elapsed = atomic_load_explicit(&texture_seconds, memory_order_relaxed);
    memcpy(regs->xmm[0], &elapsed, sizeof(elapsed));
}

static const GuestHook clock_hooks[] = {
    {"Tearaway frame duration", 0x242142, 5, {0xc5,0xfa,0x11,0x4d,0xdc}, sample_frame},
    {"Tearaway animated texture time", 0x23f500, 5, {0xe8,0x1b,0x6d,0x51,0x00}, animated_texture_time},
};
enum { clock_hook_count = sizeof(clock_hooks) / sizeof(*clock_hooks) };

size_t tearaway_frame_clock_stub_bytes(void) {
    return clock_hook_count * guest_hook_stub_size();
}

int tearaway_frame_clock_setup(uint8_t *image, uint64_t size, uint64_t entry,
                              uint8_t *stub, size_t stub_size) {
    /* The game also uses the nominal 60 Hz integer for history arrays and Bullet substeps. */
    static const uint32_t clock_data[] = {60, 0x42700000, 0x3c888889};
    static const uint8_t timestamp_scale[] = {0xc5,0xfa,0x59,0x4d,0xd8};
    static const uint8_t texture_product[] = {0xc4,0xe1,0xfb,0x2a,0xc0, 0xc5,0xfb,0x59,0xc2};
    if (!image || size != id.size || entry != id.entry ||
        memcmp(image + 0x924ea4, clock_data, sizeof(clock_data)) ||
        memcmp(image + clock_hooks[0].offset - sizeof(timestamp_scale), timestamp_scale, sizeof(timestamp_scale)) ||
        memcmp(image + clock_hooks[1].offset - sizeof(texture_product), texture_product, sizeof(texture_product)))
        return 0;
    size_t bad;
    if (!stub) return guest_hooks_verify(image, size, entry, &id, clock_hooks, clock_hook_count, &bad) == GUEST_HOOK_OK;
    if (guest_hooks_install(image, size, entry, &id, clock_hooks, clock_hook_count, stub, stub_size, &bad) != GUEST_HOOK_OK)
        return 0;
    game_step = (float *)(image + 0x924eac);
    atomic_store_explicit(&texture_seconds, 0.0, memory_order_relaxed);
    atomic_store_explicit(&last_input_ms, 0.0f, memory_order_relaxed);
    return 1;
}

typedef struct {
    uint64_t frames, world_updates, idle_frames, max_gap_ns;
    unsigned clamped, fallback, counter_resets;
    double physics, textures;
} TimingWindow;

/* SubmitFlip runs after the world's updates and before the renderer chooses its next step. */
static const uint32_t *world_count;
static const float *timing_step;
static unsigned timing_hz;
static uint64_t first_ns, last_ns, window_ns;
static uint32_t previous_world;
static double previous_textures;
static TimingWindow window;
static atomic_flag timing_lock = ATOMIC_FLAG_INIT;

static void lock_timing(void) {
    while (atomic_flag_test_and_set_explicit(&timing_lock, memory_order_acquire)) {}
}

int tearaway_timing_start(const uint8_t *image, uint64_t size, uint64_t entry, unsigned active_hz) {
    /* EU/USA 1.04: the world's update routine loads this RIP-relative counter and increments it. */
    static const uint8_t counter_site[] = {0x48,0x8d,0x05,0x28,0x37,0x65,0x00, 0x48,0x8d,0x0d,0x15,0xf1,0x33,0x00,
                                           0x31,0xd2,0xff,0x00};
    world_count = NULL;
    if (!image || size != id.size || entry != id.entry || (active_hz != 60 && active_hz != 120) ||
        memcmp(image + 0x5e5d81, counter_site, sizeof(counter_site))) return 0;
    world_count = (const uint32_t *)(image + 0xc394b0);
    timing_step = (const float *)(image + 0x924eac);
    timing_hz = active_hz;
    window = (TimingWindow){0};
    first_ns = last_ns = window_ns = 0;
    return 1;
}

void tearaway_timing_flip(uint64_t now_ns) {
    if (!world_count || !now_ns) return;
    lock_timing();
    if (now_ns <= last_ns) {
        atomic_flag_clear_explicit(&timing_lock, memory_order_release);
        return;
    }
    const uint32_t world = __atomic_load_n(world_count, __ATOMIC_RELAXED);
    const double textures = atomic_load_explicit(&texture_seconds, memory_order_relaxed);
    if (!first_ns) {
        first_ns = window_ns = now_ns;
    } else {
        ++window.frames;
        const uint64_t gap = now_ns - last_ns;
        if (gap > window.max_gap_ns) window.max_gap_ns = gap;
        const float step = *timing_step;
        if (world >= previous_world) {
            const uint32_t updates = world - previous_world;
            window.world_updates += updates;
            window.idle_frames += updates == 0;
            window.physics += updates * (double)step;
        } else {
            ++window.counter_resets;
        }
        if (timing_hz == 120) {
            window.textures += textures - previous_textures;
            const float ms = atomic_load_explicit(&last_input_ms, memory_order_relaxed);
            if (!valid_frame_ms(ms)) ++window.fallback;
            else if (step != ms * 0.001f) ++window.clamped;
        } else {
            window.textures += 1.0 / 60.0;
        }
    }
    previous_world = world;
    previous_textures = textures;
    last_ns = now_ns;
    atomic_flag_clear_explicit(&timing_lock, memory_order_release);
}

int tearaway_timing_report(uint64_t now_ns, int player_mark, char *line, size_t capacity) {
    if (!world_count || !line || !capacity) return 0;
    lock_timing();
    const TimingWindow w = window;
    const uint64_t start = first_ns, end = last_ns, from = window_ns;
    if (!player_mark) {
        window = (TimingWindow){0};
        window_ns = end;
    }
    atomic_flag_clear_explicit(&timing_lock, memory_order_release);
    if (!start) return 0;
    const double at = ((now_ns > end ? now_ns : end) - start) * 1e-9;
    const double span = (end - from) * 1e-9;
    if (!w.frames || span <= 0) {
        if (!player_mark) return 0;
        const int length = snprintf(line, capacity, "Tearaway timing mark: t=%.2fs, no new guest frames in this window", at);
        return length > 0 && (size_t)length < capacity;
    }
    const int length = snprintf(line, capacity,
             "Tearaway timing%s: t=%.2fs span=%.3fs last_flip_ago=%.3fs target=%uHz frames=%" PRIu64
             " fps=%.2f max_gap=%.1fms world_updates=%" PRIu64 " idle_frames=%" PRIu64
             " physics_est=%.3fx texture_clock=%.3fx clamped=%u fallback=%u counter_resets=%u",
             player_mark ? " mark" : "", at, span, now_ns > end ? (now_ns - end) * 1e-9 : 0.0, timing_hz,
             w.frames, w.frames / span, w.max_gap_ns * 1e-6, w.world_updates, w.idle_frames,
             w.physics / span, w.textures / span, w.clamped, w.fallback, w.counter_resets);
    return length > 0 && (size_t)length < capacity;
}
