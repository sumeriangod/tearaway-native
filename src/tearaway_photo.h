#ifndef TEARAWAY_PHOTO_H
#define TEARAWAY_PHOTO_H

#include <stddef.h>
#include <stdint.h>

int tearaway_photo_fix_focus(float *aperture, float *distance);
int tearaway_photo_install(uint8_t *image, uint64_t size, uint64_t entry,
                           uint8_t *stub, size_t stub_size);

#endif
