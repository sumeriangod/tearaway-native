// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/assert.h"
#include "common/types.h"
#include "core/address_space.h"

namespace VideoCore {

struct PageState {
    // tw: 10 + 6 bits instead of 8 + 8, same 2 bytes per page (2^28 pages). Tearaway piles more than 255 overlapping
    // cached images on one page when the first level opens (bahamutfan64 c0d9caf4); an 8-bit count wrapped to 0
    // silently and left the page writable while watched. Read watchers are deferred readbacks (64 at most).
    static constexpr u16 MaxWriteWatchers = (1u << 10) - 1;
    static constexpr u16 MaxReadWatchers = (1u << 6) - 1;
    u16 num_write_watchers : 10;
    u16 num_read_watchers : 6;

    Core::MemoryPermission WritePerm() const noexcept {
        return num_write_watchers == 0 ? Core::MemoryPermission::Write
                                       : Core::MemoryPermission::None;
    }

    Core::MemoryPermission ReadPerm() const noexcept {
        return num_read_watchers == 0 ? Core::MemoryPermission::Read
                                      : Core::MemoryPermission::None;
    }

    Core::MemoryPermission Perms() const noexcept {
        // A pending readback must block writes too, until its GPU version reaches RAM.
        return num_read_watchers != 0 ? Core::MemoryPermission::None
                                     : ReadPerm() | WritePerm();
    }

    template <s32 delta, bool is_read>
    u16 AddDelta() {
        if constexpr (is_read) {
            if constexpr (delta == 1) {
                ASSERT_MSG(num_read_watchers < MaxReadWatchers, "Too many read watchers");
                return ++num_read_watchers;
            } else if (delta == -1) {
                ASSERT_MSG(num_read_watchers > 0, "Not enough watchers");
                return --num_read_watchers;
            } else {
                return num_read_watchers;
            }
        } else {
            if constexpr (delta == 1) {
                ASSERT_MSG(num_write_watchers < MaxWriteWatchers, "Too many write watchers");
                return ++num_write_watchers;
            } else if (delta == -1) {
                ASSERT_MSG(num_write_watchers > 0, "Not enough watchers");
                return --num_write_watchers;
            } else {
                return num_write_watchers;
            }
        }
    }
};
static_assert(sizeof(PageState) == 2, "PageState: one array entry per 4 KB page of the 40-bit space");

} // namespace VideoCore
