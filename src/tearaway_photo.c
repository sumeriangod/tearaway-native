#include "tearaway_photo.h"
#include "guest_hook.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

/* A capture offsets the lens for each sample and divides by focus distance.
 * Invalid depth can shear the projection until visibility workers scan billions
 * of repeated grid cells. Use the game's autofocus limits. If no usable depth
 * was returned, keep the shot sharp with a zero aperture and a safe divisor. */
int tearaway_photo_fix_focus(float *aperture, float *distance) {
    if (*distance >= 0.1f && *distance <= 200.0f) return 0;
    *aperture = 0.0f;
    *distance = 1.0f;
    return 1;
}

static void GUEST_HOOK_ABI prepare_capture(GuestRegs *regs) {
    static atomic_flag reported = ATOMIC_FLAG_INIT;
    float aperture, distance;
    memcpy(&aperture, regs->xmm[1], sizeof(aperture));
    memcpy(&distance, regs->xmm[2], sizeof(distance));
    if (!tearaway_photo_fix_focus(&aperture, &distance)) return;
    memcpy(regs->xmm[1], &aperture, sizeof(aperture));
    memcpy(regs->xmm[2], &distance, sizeof(distance));
    if (!atomic_flag_test_and_set(&reported))
        puts("Tearaway: invalid photo focus distance, using a sharp capture");
}

/* Check both argument stores in the photo routine. EU and US use the same
 * instructions within each version. The original store runs after the hook. */
int tearaway_photo_install(uint8_t *image, uint64_t size, uint64_t entry,
                           uint8_t *stub, size_t stub_size) {
    static const struct {
        GuestImageId id;
        uint32_t offset;
    } builds[] = {
        {{0xf5c050, 0x636650}, 0x561794},
        {{0xf4c050, 0x628450}, 0x55298b},
    };
    static const uint8_t aperture_store[] = {0xc5,0xfa,0x11,0x8d,0x18,0xfa,0xff,0xff};
    if (!image || !stub) return 0;
    for (size_t i = 0; i < sizeof(builds) / sizeof(*builds); ++i) {
        if (builds[i].id.size != size || builds[i].id.entry != entry) continue;
        const GuestHook hook = {"Photo focus", builds[i].offset, 8,
            {0xc5,0xfa,0x11,0x95,0x1c,0xfa,0xff,0xff}, prepare_capture};
        if (memcmp(image + hook.offset + 15, aperture_store, sizeof(aperture_store))) return 0;
        return guest_hooks_install(image, size, entry, &builds[i].id, &hook, 1,
                                   stub, stub_size, NULL) == GUEST_HOOK_OK;
    }
    return 0;
}
