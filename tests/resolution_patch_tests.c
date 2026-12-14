#include "aln_frame_rate.h"
#include "aln_resolution.h"
#include "tearaway_frame_clock.h"
#include "tearaway_photo.h"
#include "guest_hook.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(condition) do { if (!(condition)) { printf("FAILED: %s (line %d)\n", #condition, __LINE__); ++failures; } } while (0)

static const AlnResolutionSite sites[] = {
    {16, 3, {0xc7, 0x47, 0x34}, 1080, 1, 0},
    {32, 3, {0xc7, 0x47, 0x30}, 1920, 0, 0},
};

static const AlnResolutionSite heap_sites[] = {
    {0, 4, {0x48, 0xc7, 0x45, 0x88}, 0x40000000, 0, 1},
    {8, 4, {0x48, 0xc7, 0x45, 0x88}, 0x40000000, 0, 1},
};

static void build_image(unsigned char *image) {
    memset(image, 0x90, 64);
    memcpy(image + 16, "\xc7\x47\x34\x38\x04\x00\x00", 7);
    memcpy(image + 32, "\xc7\x47\x30\x80\x07\x00\x00", 7);
}

static uint32_t immediate(const unsigned char *image, uint32_t offset) {
    uint32_t value;
    memcpy(&value, image + offset + 3, 4);
    return value;
}

static void render_target(void) {
    const AlnAspectRatio *wide = &aln_aspect_ratios[aln_aspect_index("21:9")];
    AlnResolution native = aln_render_target(&aln_resolutions[0], &aln_aspect_ratios[0]);
    CHECK(native.width == 1920 && native.height == 1080 && !native.pro_memory);
    AlnResolution ultrawide = aln_render_target(&aln_resolutions[aln_resolution_index("1440p")], wide);
    CHECK(ultrawide.width == 3360 && ultrawide.height == 1440 && ultrawide.pro_memory);
    AlnResolution quad = aln_render_target(&aln_resolutions[aln_resolution_index("1440p")], &aln_aspect_ratios[0]);
    CHECK(quad.width == 2560 && quad.height == 1440);
    const AlnResolution *four_k = &aln_resolutions[aln_resolution_index("4K")];
    const AlnResolution tearaway_4k = aln_tearaway_render_target(four_k, &aln_aspect_ratios[0]);
    CHECK(tearaway_4k.width == 3840 && tearaway_4k.height == 2160 && !tearaway_4k.pro_memory);
    const AlnResolution tearaway_wide = aln_tearaway_render_target(four_k, wide);
    CHECK(tearaway_wide.width == 5040 && tearaway_wide.height == 2160 && !tearaway_wide.pro_memory);
    const AlnAspectRatio *super = &aln_aspect_ratios[aln_aspect_index("32:9")];
    AlnResolution capped = aln_render_target(&aln_resolutions[aln_resolution_index("4K")], super);
    CHECK((long)capped.width * capped.height <= 3840L * 2160 && capped.width % 8 == 0);
}

static void resolution_patch(void) {
    unsigned char image[64];
    char error[160];
    AlnResolution target = {"x", "x", 3360, 1440, 1};
    build_image(image);
    CHECK(aln_apply_resolution(image, sizeof(image), sites, 2, &target, error, sizeof(error)));
    CHECK(immediate(image, 16) == 1440 && immediate(image, 32) == 3360);

    AlnResolution native = aln_resolutions[0];
    build_image(image);
    CHECK(aln_apply_resolution(image, sizeof(image), sites, 2, &native, error, sizeof(error)));
    CHECK(immediate(image, 16) == 1080 && immediate(image, 32) == 1920);

    build_image(image);
    image[33] = 0x46;
    CHECK(!aln_apply_resolution(image, sizeof(image), sites, 2, &target, error, sizeof(error)));
    CHECK(immediate(image, 16) == 1080 && strstr(error, "0x20"));

    build_image(image);
    CHECK(!aln_apply_resolution(image, 36, sites, 2, &target, error, sizeof(error)));
}

static void display_data_patch(void) {
    const TearawayDisplaySites display = {4, 32, 48, 0x79cbfa, 0x96400000};
    const uint32_t retail[] = {1920, 1080, 0x44f00000, 0x44870000, 0x3fe38e39};
    const uint32_t wide[] = {2520, 1080, 0x451d8000, 0x44870000, 0x40155555};
    const float retail_widgets[] = {15.0f, 30.0f};
    const float wide_widgets[] = {19.6875f, 39.375f};
    const uint32_t retail_bucket[] = {0x79cbfa, 0, 0x96400000, 0, 0x1000, 0, 0x10, 2, 1, 0};
    const AlnAspectRatio *wide_aspect = &aln_aspect_ratios[aln_aspect_index("21:9")];
    const AlnResolution target = aln_tearaway_render_target(&aln_resolutions[0], wide_aspect);
    const AlnResolution *four_k = &aln_resolutions[aln_resolution_index("4K")];
    const AlnResolution wide_4k = aln_tearaway_render_target(four_k, wide_aspect);
    unsigned char image[96], original[96], before[96];
    char error[160];
    uint64_t extra = 1, capacity;
    memset(image, 0x90, sizeof(image));
    memcpy(image + 4, retail, sizeof(retail));
    memcpy(image + 32, retail_widgets, sizeof(retail_widgets));
    memcpy(image + 48, retail_bucket, sizeof(retail_bucket));
    memcpy(original, image, sizeof(image));
    const size_t truncated[] = {23, 39, 87};
    for (size_t i = 0; i < sizeof(truncated) / sizeof(*truncated); ++i) {
        CHECK(!aln_apply_display_data(image, truncated[i], &display, &wide_4k, &extra, error, sizeof(error)));
        CHECK(extra == 0 && !memcmp(image, original, sizeof(image)));
    }
    CHECK(aln_apply_display_data(image, sizeof(image), &display, &target, &extra, error, sizeof(error)));
    CHECK(extra == 0 && !memcmp(image + 48, retail_bucket, sizeof(retail_bucket)));
    CHECK(!memcmp(image + 4, wide, sizeof(wide)) && image[3] == 0x90 && image[24] == 0x90);
    CHECK(!memcmp(image + 32, wide_widgets, sizeof(wide_widgets)) && image[31] == 0x90 && image[40] == 0x90);

    const uint32_t corrupt[] = {20, 32, 48, 56, 84};
    for (size_t i = 0; i < sizeof(corrupt) / sizeof(*corrupt); ++i) {
        memcpy(image, original, sizeof(image));
        image[corrupt[i]] ^= 1;
        memcpy(before, image, sizeof(image));
        extra = 1;
        CHECK(!aln_apply_display_data(image, sizeof(image), &display, &wide_4k, &extra, error, sizeof(error)));
        CHECK(extra == 0 && !memcmp(image, before, sizeof(image)));
    }

    const AlnResolution *quad = &aln_resolutions[aln_resolution_index("1440p")];
    memcpy(image, original, sizeof(image));
    CHECK(aln_apply_display_data(image, sizeof(image), &display, quad, &extra, error, sizeof(error)));
    CHECK(extra > 0 && extra < (1024u << 20) && !memcmp(image + 32, retail_widgets, sizeof(retail_widgets)));
    memcpy(&capacity, image + 56, sizeof(capacity));
    CHECK(capacity == UINT64_C(0x96400000) + extra);

    memcpy(image, original, sizeof(image));
    CHECK(aln_apply_display_data(image, sizeof(image), &display, &wide_4k, &extra, error, sizeof(error)));
    memcpy(&capacity, image + 56, sizeof(capacity));
    const uint32_t dimensions[] = {5040, 2160};
    CHECK(!memcmp(image + 4, dimensions, sizeof(dimensions)) && !memcmp(image + 32, wide_widgets, sizeof(wide_widgets)));
    CHECK(extra == (1024u << 20) && capacity == UINT64_C(0x96400000) + extra);
    CHECK(!memcmp(image + 40, original + 40, 16) && !memcmp(image + 64, original + 64, sizeof(image) - 64));

    const TearawayDisplaySites base_display = {4, 32, 48, 0, 0x9ea00000};
    const uint64_t base_bucket[] = {0, 0x9ea00000};
    memcpy(image, original, sizeof(image));
    memcpy(image + 48, base_bucket, sizeof(base_bucket));
    CHECK(!aln_apply_display_data(image, sizeof(image), &display, &wide_4k, &extra, error, sizeof(error)));
    CHECK(aln_apply_display_data(image, sizeof(image), &base_display, &wide_4k, &extra, error, sizeof(error)));
    memcpy(&capacity, image + 56, sizeof(capacity));
    CHECK(extra == (1024u << 20) && capacity == UINT64_C(0x9ea00000) + extra);
}

static void heap_budget(void) {
    const uint32_t retail = 0x40000000;
    const AlnResolution native = aln_resolutions[0];
    const AlnResolution wide = {"x", "x", 3360, 1440, 1};
    const AlnResolution low = aln_resolutions[aln_resolution_index("720p")];
    const AlnResolution quad = {"x", "x", 2560, 1440, 1};
    const AlnResolution four_k = aln_resolutions[aln_resolution_index("4K")];
    CHECK(aln_scaled_budget(retail, &native) == retail);
    CHECK(aln_scaled_budget(retail, &low) == retail);
    CHECK(aln_scaled_budget(retail, &wide) == 0x7fe00000u);
    CHECK(aln_scaled_budget(retail, &four_k) == 0x7fe00000u);
    const uint32_t quad_budget = aln_scaled_budget(retail, &quad);
    CHECK(quad_budget > retail && quad_budget < 0x7fe00000u && quad_budget % (2u << 20) == 0);
    CHECK(quad_budget >= (uint64_t)retail * 2560 * 1440 / (1920 * 1080));
    CHECK(aln_scaled_budget(0, &wide) == 0);

    CHECK(aln_budget_growth(heap_sites, 2, &native) == 0);
    CHECK(aln_budget_growth(heap_sites, 2, &wide) == 0x7fe00000u - retail);
    CHECK(aln_budget_growth(sites, 2, &wide) == 0);
    CHECK(aln_budget_growth(heap_sites, 0, &wide) == 0);

    unsigned char image[32];
    char error[160];
    memset(image, 0x90, sizeof(image));
    memcpy(image, "\x48\xc7\x45\x88\x00\x00\x00\x40", 8);
    memcpy(image + 8, "\x48\xc7\x45\x88\x00\x00\x00\x40", 8);
    CHECK(aln_apply_resolution(image, sizeof(image), heap_sites, 2, &wide, error, sizeof(error)));
    uint32_t first, second;
    memcpy(&first, image + 4, 4);
    memcpy(&second, image + 12, 4);
    CHECK(first == 0x7fe00000u && second == 0x7fe00000u);
    CHECK(image[0] == 0x48 && image[3] == 0x88);

    memcpy(image + 8, "\x48\xc7\x45\x90\x00\x00\x00\x40", 8);
    memcpy(image + 4, "\x00\x00\x00\x40", 4);
    CHECK(!aln_apply_resolution(image, sizeof(image), heap_sites, 2, &wide, error, sizeof(error)));
    memcpy(&first, image + 4, 4);
    CHECK(first == 0x40000000u);
}

static void frame_rate_patch(void) {
    static const AlnFrameRatePatch patch = {8, {0x48, 0x8b, 0x47, 0x28}, {0x31, 0xc0, 0xc3, 0x90}};
    unsigned char image[16];
    char error[160];
    memset(image, 0xcc, sizeof(image));
    memcpy(image + 8, patch.original, 4);
    CHECK(aln_apply_frame_rate(image, sizeof(image), &patch, error, sizeof(error)));
    CHECK(!memcmp(image + 8, patch.replacement, 4) && image[7] == 0xcc && image[12] == 0xcc);
    CHECK(!aln_apply_frame_rate(image, sizeof(image), &patch, error, sizeof(error)));
    CHECK(!aln_apply_frame_rate(image, 10, &patch, error, sizeof(error)));
}

/* ALN-AWMHBY: Original (the default) leaves the binding as the game has it, so the scripts' 29.97 and 59.94 reach the
 * engine; only Enhanced writes the no-op. Both refuse a binding that is not the build's. */
static void gameplay_frame_rate(void) {
    static const AlnFrameRatePatch patch = {8, {0x48, 0x8b, 0x47, 0x28}, {0x31, 0xc0, 0xc3, 0x90}};
    unsigned char image[16], before[16];
    char error[160];
    memset(image, 0xcc, sizeof(image));
    memcpy(image + 8, patch.original, 4);
    memcpy(before, image, sizeof(image));

    CHECK(aln_parse_gameplay_frame_rate("60") == ALN_GAMEPLAY_FPS_ENHANCED);
    CHECK(aln_parse_gameplay_frame_rate("30") == ALN_GAMEPLAY_FPS_ORIGINAL);
    const char *other[] = {NULL, "", "0", "59.94", "60 ", " 60", "120", "original"};
    for (size_t i = 0; i < sizeof(other) / sizeof(*other); ++i)
        CHECK(aln_parse_gameplay_frame_rate(other[i]) == ALN_GAMEPLAY_FPS_ORIGINAL);

    CHECK(aln_apply_gameplay_frame_rate(image, sizeof(image), &patch, ALN_GAMEPLAY_FPS_ORIGINAL, error, sizeof(error)));
    CHECK(!memcmp(image, before, sizeof(image)));
    CHECK(aln_apply_gameplay_frame_rate(image, sizeof(image), &patch, ALN_GAMEPLAY_FPS_ENHANCED, error, sizeof(error)));
    CHECK(!memcmp(image + 8, patch.replacement, 4) && image[7] == 0xcc && image[12] == 0xcc);

    memcpy(image, before, sizeof(image));
    image[9] ^= 1;
    memcpy(before, image, sizeof(image));
    CHECK(!aln_apply_gameplay_frame_rate(image, sizeof(image), &patch, ALN_GAMEPLAY_FPS_ORIGINAL, error, sizeof(error)));
    CHECK(strstr(error, "0x8") != NULL);
    CHECK(!aln_apply_gameplay_frame_rate(image, sizeof(image), &patch, ALN_GAMEPLAY_FPS_ENHANCED, error, sizeof(error)));
    CHECK(!memcmp(image, before, sizeof(image)));
    CHECK(!aln_apply_gameplay_frame_rate(image, 10, &patch, ALN_GAMEPLAY_FPS_ORIGINAL, error, sizeof(error)));
}

static void timing_diagnostics(unsigned char *image, size_t size, size_t entry) {
    const uint64_t second = 1000000000;
    const unsigned char counter_site[] = {0x48,0x8d,0x05,0x28,0x37,0x65,0x00,0x48,0x8d,
                                          0x0d,0x15,0xf1,0x33,0x00,0x31,0xd2,0xff,0x00};
    char line[384];
    CHECK(!tearaway_timing_start(image, size, entry, 60));
    memcpy(image + 0x5e5d81, counter_site, sizeof(counter_site));
    CHECK(tearaway_timing_start(image, size, entry, 60));
    CHECK(!tearaway_timing_report(second, 1, line, sizeof(line)));
    for (uint32_t i = 0; i <= 60; ++i) {
        memcpy(image + 0xc394b0, &i, sizeof(i));
        tearaway_timing_flip(second + second * i / 60);
    }
    tearaway_timing_flip(second);  /* Ignore a late timestamp without rewinding the next window. */
    CHECK(tearaway_timing_report(2 * second, 1, line, sizeof(line)));
    CHECK(strstr(line, "timing mark: t=1.00s") && strstr(line, "frames=60 fps=60.00"));
    CHECK(tearaway_timing_report(2 * second, 0, line, sizeof(line)));
    CHECK(strstr(line, "world_updates=60 idle_frames=0 physics_est=1.000x texture_clock=1.000x"));
    for (uint32_t i = 1; i <= 60; ++i) tearaway_timing_flip(2 * second + second * i / 60);
    CHECK(tearaway_timing_report(3 * second, 0, line, sizeof(line)));
    CHECK(strstr(line, "world_updates=0 idle_frames=60 physics_est=0.000x"));
    CHECK(!tearaway_timing_report(3 * second, 0, line, sizeof(line)));
    CHECK(tearaway_timing_report(3 * second, 1, line, sizeof(line)) && strstr(line, "no new guest frames"));
    memset(image + 0xc394b0, 0, sizeof(uint32_t));
    tearaway_timing_flip(4 * second);
    CHECK(tearaway_timing_report(4 * second, 0, line, sizeof(line)));
    CHECK(strstr(line, "max_gap=1000.0ms world_updates=0") && strstr(line, "counter_resets=1"));
    CHECK(tearaway_timing_start(image, size, entry, 120));
    tearaway_timing_flip(second);
    tearaway_timing_flip(second + second / 120);
    CHECK(tearaway_timing_report(2 * second, 1, line, sizeof(line)));
    CHECK(strstr(line, "last_flip_ago=0.992s target=120Hz") && strstr(line, "fallback=1"));
    CHECK(!tearaway_timing_start(image, size, entry + 1, 120));
    CHECK(!tearaway_timing_report(2 * second, 1, line, sizeof(line)));
}

static void tearaway_clock(void) {
    double elapsed = 0;
    CHECK(fabsf(tearaway_advance_frame_clock(&elapsed, 1000.f/120) - 1.f/120) < 1e-6f);
    CHECK(fabsf(tearaway_advance_frame_clock(&elapsed, 1000.f/75) - 1.f/75) < 1e-6f);
    CHECK(tearaway_advance_frame_clock(&elapsed, 0.1f) == 1.f/480 && tearaway_advance_frame_clock(&elapsed, 100) == 1.f/30);
    const double before_stall = elapsed;
    CHECK(tearaway_advance_frame_clock(&elapsed, 250) == 1.f/60 && tearaway_advance_frame_clock(&elapsed, NAN) == 1.f/60);
    CHECK(tearaway_advance_frame_clock(&elapsed, 0) == 1.f/60 && tearaway_advance_frame_clock(&elapsed, -1) == 1.f/60);
    CHECK(fabs(elapsed - before_stall - 4.0/60.0) < 1e-9);
    elapsed = 0;
    /* Both messenger GIFs have twenty 60 ms poses. Variable frame times must preserve their 1.2 s cycle. */
    for (int i = 0; i < 72; ++i) {
        tearaway_advance_frame_clock(&elapsed, 5);
        tearaway_advance_frame_clock(&elapsed, 1000.f/60 - 5);
    }
    CHECK(fabs(elapsed - 1.2) < 1e-6);

    const size_t size = 0xf4c050, entry = 0x628450, site = 0x242142, gif = 0x23f500;
    const size_t stub_bytes = tearaway_frame_clock_stub_bytes();
    const uint32_t clock[] = {60, 0x42700000, 0x3c888889};
    const unsigned char instructions[] = {0xc5,0xfa,0x59,0x4d,0xd8, 0xc5,0xfa,0x11,0x4d,0xdc};
    const unsigned char texture[] = {0xc4,0xe1,0xfb,0x2a,0xc0, 0xc5,0xfb,0x59,0xc2, 0xe8,0x1b,0x6d,0x51,0x00};
    unsigned char *image = calloc(1, size + stub_bytes);
    CHECK(image != NULL);
    if (!image) return;
    memcpy(image + 0x924ea4, clock, sizeof(clock));
    memcpy(image + site - 5, instructions, sizeof(instructions));
    memcpy(image + gif - 9, texture, sizeof(texture));
    CHECK(tearaway_frame_clock_setup(image, size, entry, NULL, 0));
    CHECK(!tearaway_frame_clock_setup(image, size, entry + 1, image + size, stub_bytes));
    CHECK(!tearaway_frame_clock_setup(image, size, entry, image + size, 1));
    image[site] ^= 1;
    CHECK(!tearaway_frame_clock_setup(image, size, entry, image + size, stub_bytes));
    image[site] ^= 1;
    image[0x924eac] ^= 1;
    CHECK(!tearaway_frame_clock_setup(image, size, entry, image + size, stub_bytes));
    image[0x924eac] ^= 1;
    image[gif] ^= 1;
    CHECK(!tearaway_frame_clock_setup(image, size, entry, image + size, stub_bytes));
    image[gif] ^= 1;
    CHECK(!memcmp(image + site - 5, instructions, sizeof(instructions)) && image[size] == 0);
    CHECK(tearaway_frame_clock_setup(image, size, entry, image + size, stub_bytes));
    CHECK(image[site] == 0xe9 && image[gif] == 0xe9 && !memcmp(image + 0x924ea4, clock, sizeof(clock)));
    timing_diagnostics(image, size, entry);
    free(image);
}

static void tearaway_base_clock(void) {
    const size_t size = 0xf5c050, entry = 0x636650, site = 0x247ee2, gif = 0x245590;
    const size_t stub_bytes = tearaway_frame_clock_stub_bytes();
    const uint32_t clock[] = {60, 0x42700000, 0x3c888889};
    const uint8_t instructions[] = {0xc5,0xfa,0x59,0x4d,0xd8, 0xc5,0xfa,0x11,0x4d,0xdc};
    const uint8_t texture[] = {0xc4,0xe1,0xfb,0x2a,0xc0, 0x48,0x8d,0x05,0x1c,0x39,0x70,0x00,
                               0xc5,0xe8,0x57,0xd2, 0xc5,0xea,0x5a,0x10, 0xc5,0xfb,0x59,0xc2,
                               0xc5,0xf2,0x5a,0xc9, 0xe8,0xbb,0x3e,0x53,0x00};
    const uint8_t counter_site[] = {0x48,0x8d,0x05,0x98,0x99,0x66,0x00, 0xff,0x00,
                                    0x48,0x8d,0x0d,0x53,0x56,0x35,0x00, 0xb8,0x3c,0x00,0x00,0x00,
                                    0x31,0xd2,0xf7,0x31};
    unsigned char *image = calloc(1, size + stub_bytes);
    CHECK(image != NULL);
    if (!image) return;
    memcpy(image + 0x948e94, clock, sizeof(clock));
    memcpy(image + site - 5, instructions, sizeof(instructions));
    memcpy(image + gif - 28, texture, sizeof(texture));
    memcpy(image + 0x5f3831, counter_site, sizeof(counter_site));
    CHECK(tearaway_frame_clock_setup(image, size, entry, NULL, 0));
    image[gif - 8] ^= 1;
    CHECK(!tearaway_frame_clock_setup(image, size, entry, image + size, stub_bytes));
    CHECK(image[site] == instructions[5] && image[gif] == 0xe8 && image[size] == 0);
    image[gif - 8] ^= 1;
    CHECK(tearaway_frame_clock_setup(image, size, entry, image + size, stub_bytes));
    CHECK(image[site] == 0xe9 && image[gif] == 0xe9);
    CHECK(tearaway_timing_start(image, size, entry, 120));
    CHECK(!tearaway_timing_start(image, size, entry + 1, 120));
    free(image);
}

static void photo_focus(void) {
    const float bad[] = {0.000223019495f, 6.650699629e-18f, 0.0f, -1.0f,
                         0.099f, 201.0f, INFINITY, -INFINITY, NAN};
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); ++i) {
        float aperture = 0.15f, distance = bad[i];
        CHECK(tearaway_photo_fix_focus(&aperture, &distance));
        CHECK(aperture == 0.0f && distance == 1.0f);
        CHECK(!tearaway_photo_fix_focus(&aperture, &distance));
    }
    const float good[] = {0.1f, 0.5f, 1.0f, 11.25f, 200.0f};
    for (size_t i = 0; i < sizeof(good) / sizeof(*good); ++i) {
        float aperture = 0.15f, distance = good[i];
        CHECK(!tearaway_photo_fix_focus(&aperture, &distance));
        CHECK(aperture == 0.15f && distance == good[i]);
    }

    static const struct { uint32_t size, entry, site; } cases[] = {
        {0xf5c050, 0x636650, 0x561794},
        {0xf4c050, 0x628450, 0x55298b},
    };
    const size_t bytes = guest_hook_stub_size();
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        const uint32_t size = cases[i].size, entry = cases[i].entry;
        uint8_t *image = calloc(1, size + bytes);
        CHECK(image != NULL);
        if (!image) return;
        uint8_t *stub = image + size, *site = image + cases[i].site;
        const uint8_t focus[] = {0xc5,0xfa,0x11,0x95,0x1c,0xfa,0xff,0xff};
        const uint8_t aperture[] = {0xc5,0xfa,0x11,0x8d,0x18,0xfa,0xff,0xff};
        memcpy(site, focus, sizeof(focus));
        CHECK(!tearaway_photo_install(image, size, entry, stub, bytes));
        memcpy(site + 15, aperture, sizeof(aperture));
        CHECK(!tearaway_photo_install(image, size - 1, entry, stub, bytes));
        CHECK(!tearaway_photo_install(image, size, entry + 1, stub, bytes));
        CHECK(!tearaway_photo_install(image, size, entry, stub, bytes - 1));
        site[3] ^= 1;
        CHECK(!tearaway_photo_install(image, size, entry, stub, bytes));
        site[3] ^= 1;
        CHECK(!memcmp(site, focus, sizeof(focus)) && !stub[0]);
        CHECK(tearaway_photo_install(image, size, entry, stub, bytes));
        CHECK(site[0] == 0xe9 && stub[0] != 0 && !memcmp(site + 15, aperture, sizeof(aperture)));
        free(image);
    }
}

int main(void) {
    render_target();
    resolution_patch();
    display_data_patch();
    heap_budget();
    frame_rate_patch();
    gameplay_frame_rate();
    tearaway_clock();
    tearaway_base_clock();
    photo_focus();
    if (!failures) puts("resolution and frame rate patch tests passed");
    return failures ? 1 : 0;
}
