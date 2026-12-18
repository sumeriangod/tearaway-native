// SPDX-License-Identifier: GPL-2.0-or-later
// aln: small read-only guest buffers (constants) copied by the GPU command thread (stage A of
// the draw pipeline, vk_draw_pipe.h) into this ring, so the draw recording thread only binds
// them. Positions are monotonic byte counts; a region is reused once the submission that
// recorded its last draw has completed on the GPU. Stage B stamps each packet it records with
// the submission tick (Stamp), stage A retires stamps whose tick the GPU has passed.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <span>
#include <xxhash.h>

#include "aln_toggles.h"
#include "common/alignment.h"

#include "common/assert.h"
#include "common/types.h"
#include "video_core/buffer_cache/buffer.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

namespace Vulkan {

class ConstantRing {
public:
    static constexpr u64 Capacity = 32ull << 20;

    ConstantRing(const Instance& instance, Scheduler& scheduler_)
        : scheduler{scheduler_},
          buffer{instance, 0, Capacity + ImmutableCapacity, VideoCore::MemoryType::Stream,
                 "aln constant ring"},
          cache_alignment{std::max({instance.UniformMinAlignment(), instance.StorageMinAlignment(),
                                    instance.NonCoherentAtomSize()})} {
        ASSERT(!buffer.mapped_data.empty());
    }

    [[nodiscard]] vk::Buffer Handle() const noexcept {
        return buffer.Handle();
    }

    /// Stage A: `size` bytes at `alignment`; returns the ring offset, or nullopt when the ring is
    /// still in use by the GPU (the caller leaves the binding to stage B).
    std::optional<u64> Allocate(u64 size, u64 alignment) {
        u64 at = (position + alignment - 1) & ~(alignment - 1);
        if (at % Capacity + size > Capacity) {
            at += Capacity - at % Capacity; // wrap to the ring start
        }
        const auto in_use = [&] { return at + size > Capacity && at + size - Capacity > retired; };
        if (in_use()) {
            Retire();
            if (in_use()) {
                return std::nullopt;
            }
        }
        position = at + size;
        return at % Capacity;
    }

    [[nodiscard]] u8* Data(u64 offset) noexcept {
        return buffer.mapped_data.data() + offset;
    }

    /// Stage A, after writing: makes the bytes visible to the GPU.
    void Flush(u64 offset, u64 size) {
        buffer.Flush(offset, size);
    }

    /// Stage A: keeps frequently repeated shader snapshots in a write-once region.
    /// These offsets stay valid for the lifetime of the ring, even across submissions.
    std::optional<u64> UploadImmutable(std::span<const std::byte> data) {
        if (data.empty() || data.size() > MaxImmutableCopy) {
            return std::nullopt;
        }
        if (AlnStats::enabled) {
            AlnStats::read_only_stream_copies.fetch_add(1, std::memory_order_relaxed);
        }
        const u64 hash = XXH3_64bits(data.data(), data.size());
        auto& entry = immutable_entries[hash % immutable_entries.size()];
        if (entry.size != 0) {
            if (entry.hash != hash || entry.size != data.size() ||
                std::memcmp(immutable_bytes.data() + entry.offset, data.data(), data.size()) != 0) {
                return std::nullopt;
            }
            if (AlnStats::enabled) {
                AlnStats::read_only_stream_reuses.fetch_add(1, std::memory_order_relaxed);
                AlnStats::read_only_stream_bytes_saved.fetch_add(data.size(), std::memory_order_relaxed);
            }
            return Capacity + entry.offset;
        }
        // Admit a snapshot on its second occurrence so one-off per-draw constants use the ring.
        if (!entry.seen || entry.hash != hash) {
            entry.seen = true;
            entry.hash = hash;
            return std::nullopt;
        }
        const u64 offset = Common::AlignUp(Capacity + immutable_end, cache_alignment) - Capacity;
        if (offset + data.size() > ImmutableCapacity) {
            return std::nullopt;
        }
        // Keep a CPU copy so lookups never read from write-combined GPU-visible memory.
        auto* snapshot = immutable_bytes.data() + offset;
        std::memcpy(snapshot, data.data(), data.size());
        std::memcpy(Data(Capacity + offset), snapshot, data.size());
        Flush(Capacity + offset, data.size());
        entry.offset = offset;
        entry.size = data.size();
        immutable_end = offset + data.size();
        return Capacity + offset;
    }

    /// Stage A: the position the next packet's allocations end at.
    [[nodiscard]] u64 Position() const noexcept {
        return position;
    }

    /// Stage B, after recording a packet whose allocations end at `end`. Stamps of one
    /// submission tick are merged: only the last end per tick is published.
    void Stamp(u64 end) {
        if (end == pending_end) {
            return;
        }
        const u64 tick = scheduler.CurrentTick();
        if (tick != pending_tick && pending_end != last_published) {
            Publish(pending_end, pending_tick);
        }
        pending_end = end;
        pending_tick = tick;
    }

private:
    static constexpr u64 ImmutableCapacity = 1ull << 20;
    static constexpr size_t MaxImmutableCopy = 1024;
    struct ImmutableEntry {
        u64 hash{};
        u64 offset{};
        size_t size{};
        bool seen{};
    };

    void Publish(u64 end, u64 tick) {
        const u64 at = stamps_head.load(std::memory_order_relaxed);
        if (at - stamps_tail.load(std::memory_order_acquire) >= stamps.size()) {
            return; // full: this region retires with a later stamp
        }
        stamps[at % stamps.size()] = {end, tick};
        stamps_head.store(at + 1, std::memory_order_release);
        last_published = end;
    }

    void Retire() {
        auto* semaphore = scheduler.GetWorkSemaphore();
        semaphore->Refresh();
        u64 at = stamps_tail.load(std::memory_order_relaxed);
        const u64 head = stamps_head.load(std::memory_order_acquire);
        while (at < head && semaphore->IsFree(stamps[at % stamps.size()].tick)) {
            retired = stamps[at % stamps.size()].end;
            ++at;
        }
        stamps_tail.store(at, std::memory_order_release);
    }

    struct StampEntry {
        u64 end;
        u64 tick;
    };
    Scheduler& scheduler;
    VideoCore::Buffer buffer;
    const u64 cache_alignment;
    std::array<std::byte, ImmutableCapacity> immutable_bytes;
    std::array<ImmutableEntry, 4096> immutable_entries{};
    u64 immutable_end{};
    u64 position = 0;     ///< stage A
    u64 retired = 0;      ///< stage A: the GPU is done with everything before this
    u64 pending_end = 0, pending_tick = 0, last_published = 0; ///< stage B
    std::array<StampEntry, 1024> stamps{};
    alignas(64) std::atomic<u64> stamps_head{0}; ///< stage B writes
    alignas(64) std::atomic<u64> stamps_tail{0}; ///< stage A reads
};

} // namespace Vulkan
