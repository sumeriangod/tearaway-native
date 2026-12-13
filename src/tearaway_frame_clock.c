#include "tearaway_frame_clock.h"

#include <stdatomic.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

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

enum { clock_hook_count = 2 };

typedef struct {
    GuestImageId id;
    uint32_t clock_data;
    GuestHook hooks[clock_hook_count];
    uint8_t texture_product[28];
    size_t texture_product_size;
    uint32_t world_counter_site, world_counter;
    uint8_t counter_signature[25];
    size_t counter_signature_size;
} TearawayClockImage;

/* The European and American executables use the same sites within each version. */
static const TearawayClockImage clock_images[] = {
    {
        .id = {0xf5c050, 0x636650},
        .clock_data = 0x948e94,
        .hooks = {
            {"Tearaway frame duration", 0x247ee2, 5, {0xc5,0xfa,0x11,0x4d,0xdc}, sample_frame},
            {"Tearaway animated texture time", 0x245590, 5, {0xe8,0xbb,0x3e,0x53,0x00}, animated_texture_time},
        },
        .texture_product = {0xc4,0xe1,0xfb,0x2a,0xc0, 0x48,0x8d,0x05,0x1c,0x39,0x70,0x00,
                            0xc5,0xe8,0x57,0xd2, 0xc5,0xea,0x5a,0x10, 0xc5,0xfb,0x59,0xc2,
                            0xc5,0xf2,0x5a,0xc9},
        .texture_product_size = 28,
        .world_counter_site = 0x5f3831,
        .world_counter = 0xc5d1d0,
        .counter_signature = {0x48,0x8d,0x05,0x98,0x99,0x66,0x00, 0xff,0x00,
                              0x48,0x8d,0x0d,0x53,0x56,0x35,0x00, 0xb8,0x3c,0x00,0x00,0x00,
                              0x31,0xd2,0xf7,0x31},
        .counter_signature_size = 25,
    },
    {
        .id = {0xf4c050, 0x628450},
        .clock_data = 0x924ea4,
        .hooks = {
            {"Tearaway frame duration", 0x242142, 5, {0xc5,0xfa,0x11,0x4d,0xdc}, sample_frame},
            {"Tearaway animated texture time", 0x23f500, 5, {0xe8,0x1b,0x6d,0x51,0x00}, animated_texture_time},
        },
        .texture_product = {0xc4,0xe1,0xfb,0x2a,0xc0, 0xc5,0xfb,0x59,0xc2},
        .texture_product_size = 9,
        .world_counter_site = 0x5e5d81,
        .world_counter = 0xc394b0,
        .counter_signature = {0x48,0x8d,0x05,0x28,0x37,0x65,0x00, 0x48,0x8d,0x0d,0x15,0xf1,0x33,0x00,
                              0x31,0xd2,0xff,0x00},
        .counter_signature_size = 18,
    },
};

static const TearawayClockImage *clock_image(uint64_t size, uint64_t entry) {
    for (size_t i = 0; i < sizeof(clock_images) / sizeof(*clock_images); ++i) {
        if (clock_images[i].id.size == size && clock_images[i].id.entry == entry)
            return &clock_images[i];
    }
    return NULL;
}

size_t tearaway_frame_clock_stub_bytes(void) {
    return clock_hook_count * guest_hook_stub_size();
}

int tearaway_frame_clock_setup(uint8_t *image, uint64_t size, uint64_t entry,
                              uint8_t *stub, size_t stub_size) {
    /* The game also uses the nominal 60 Hz integer for history arrays and Bullet substeps. */
    static const uint32_t clock_data[] = {60, 0x42700000, 0x3c888889};
    static const uint8_t timestamp_scale[] = {0xc5,0xfa,0x59,0x4d,0xd8};
    const TearawayClockImage *build = clock_image(size, entry);
    if (!image || !build || memcmp(image + build->clock_data, clock_data, sizeof(clock_data)) ||
        memcmp(image + build->hooks[0].offset - sizeof(timestamp_scale), timestamp_scale, sizeof(timestamp_scale)) ||
        memcmp(image + build->hooks[1].offset - build->texture_product_size,
               build->texture_product, build->texture_product_size))
        return 0;
    size_t bad;
    if (!stub)
        return guest_hooks_verify(image, size, entry, &build->id, build->hooks, clock_hook_count, &bad) == GUEST_HOOK_OK;
    if (guest_hooks_install(image, size, entry, &build->id, build->hooks, clock_hook_count,
                            stub, stub_size, &bad) != GUEST_HOOK_OK)
        return 0;
    game_step = (float *)(image + build->clock_data + 2 * sizeof(uint32_t));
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
    /* Check the world update routine that increments the RIP-relative counter. */
    const TearawayClockImage *build = clock_image(size, entry);
    world_count = NULL;
    if (!image || !build || (active_hz != 60 && active_hz != 120) ||
        memcmp(image + build->world_counter_site, build->counter_signature, build->counter_signature_size))
        return 0;
    world_count = (const uint32_t *)(image + build->world_counter);
    timing_step = (const float *)(image + build->clock_data + 2 * sizeof(uint32_t));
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
