// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <cstdlib>
#include <string_view>

#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"

namespace Vulkan {

void GpuProfiler::Init(const Instance& instance, Scheduler& scheduler) {
    const char* env = std::getenv("ALN_GPU_PROFILE");
    const bool temporal_only = env && std::string_view{env} == "temporal";
    if ((!temporal_only && (!env || env[0] != '1')) || instance_ptr) {
        return;
    }
    instance_ptr = new GpuProfiler(instance, scheduler, temporal_only);
}

GpuProfiler::GpuProfiler(const Instance& instance, Scheduler& scheduler_, bool temporal_only_)
    : device{instance.GetDevice()}, scheduler{scheduler_}, temporal_only{temporal_only_} {
    const vk::QueryPoolCreateInfo info = {
        .queryType = vk::QueryType::eTimestamp,
        .queryCount = NumSlices * SliceQueries,
    };
    pool = Check<"create timestamp query pool">(device.createQueryPoolUnique(info));
    device.resetQueryPool(*pool, 0, NumSlices * SliceQueries);
    period_ns = instance.GetPhysicalDevice().getProperties().limits.timestampPeriod;
    for (auto& k : keys) {
        k.reserve(SliceQueries);
    }
    std::printf("GPU profile: %s (timestamp period %.2f ns)\n",
                temporal_only ? "temporal upscaling only" : "on", period_ns);
}

void GpuProfiler::RecordTemporalCpu(std::chrono::steady_clock::duration acquire,
                                    std::chrono::steady_clock::duration recording) {
    using Milliseconds = std::chrono::duration<double, std::milli>;
    temporal_cpu_acquire_ms += Milliseconds{acquire}.count();
    temporal_cpu_recording_ms += Milliseconds{recording}.count();
    ++temporal_cpu_frames;
}

void GpuProfiler::WriteTimestamp(u64 key) {
    if (pending[slice]) return; // the device still owns these queries
    if (used[slice] + 1 >= SliceQueries) {
        return; // the frame's slice is full: the rest of the frame goes to the last label
    }
    // Outside render passes: radv_CmdWriteTimestamp2 crashed inside some. Marks sit where a
    // pass, dispatch or submission ends anyway.
    scheduler.EndRendering();
    const u32 query = slice * SliceQueries + used[slice]++;
    keys[slice].push_back(key);
    current = key;
    scheduler.Record([pool = *pool, query](vk::CommandBuffer cmdbuf) {
        cmdbuf.writeTimestamp2(vk::PipelineStageFlagBits2::eAllCommands, pool, query);
    });
}

void GpuProfiler::BeginFrame() {
    // Close the frame: one more timestamp without a label.
    if (!pending[slice] && used[slice] > 0 && used[slice] < SliceQueries) {
        scheduler.EndRendering();
        const u32 query = slice * SliceQueries + used[slice]++;
        scheduler.Record([pool = *pool, query](vk::CommandBuffer cmdbuf) {
            cmdbuf.writeTimestamp2(vk::PipelineStageFlagBits2::eAllCommands, pool, query);
        });
        pending[slice] = true;
    }
    slice = (slice + 1) % NumSlices;
    if (temporal_only) current = 0;
    // Sample only completed GPU work in temporal mode. Skip this frame's timestamps
    // if the queries are still busy, and try to collect them again on the next turn.
    if (pending[slice] && !Collect(slice) && temporal_only) {
        Print();
        return;
    }
    if (used[slice]) {
        device.resetQueryPool(*pool, slice * SliceQueries, used[slice]);
    }
    used[slice] = 0;
    keys[slice].clear();
    pending[slice] = false;
    Print();
}

bool GpuProfiler::Collect(u32 which) {
    const u32 count = used[which];
    std::vector<u64> stamps(count);
    auto flags = vk::QueryResultFlags{vk::QueryResultFlagBits::e64};
    if (!temporal_only) flags |= vk::QueryResultFlagBits::eWait;
    const auto result = device.getQueryPoolResults(
        *pool, which * SliceQueries, count, count * sizeof(u64), stamps.data(), sizeof(u64), flags);
    if (result != vk::Result::eSuccess) {
        return false;
    }
    for (u32 i = 0; i + 1 < count; ++i) {
        const auto key = keys[which][i];
        if (temporal_only && key == 0) continue;
        const double ms = double(stamps[i + 1] - stamps[i]) * period_ns / 1e6;
        auto& total = totals[key];
        total.ms += ms;
        ++total.segments;
    }
    ++frames;
    return true;
}

void GpuProfiler::Print() {
    const auto now = std::chrono::steady_clock::now();
    if (now - window < std::chrono::seconds(5) || frames == 0) {
        return;
    }
    window = now;
    std::vector<std::pair<u64, Total>> sorted(totals.begin(), totals.end());
    std::ranges::sort(sorted, [](const auto& a, const auto& b) { return a.second.ms > b.second.ms; });
    double sum = 0;
    for (const auto& [key, total] : sorted) {
        sum += total.ms;
    }
    std::printf("GPU profile: %.2f ms/frame over %llu frames, %zu labels\n", sum / frames,
                static_cast<unsigned long long>(frames), sorted.size());
    for (size_t i = 0; i < std::min<size_t>(sorted.size(), 30); ++i) {
        const auto& [key, total] = sorted[i];
        std::printf("  %6.3f ms/frame %5.1f/frame  %s\n", total.ms / frames,
                    double(total.segments) / frames, described[key].c_str());
    }
    if (temporal_cpu_frames) {
        std::printf("Temporal CPU: command buffer %.3f ms, recording %.3f ms per frame (%llu frames)\n",
                    temporal_cpu_acquire_ms / temporal_cpu_frames,
                    temporal_cpu_recording_ms / temporal_cpu_frames,
                    static_cast<unsigned long long>(temporal_cpu_frames));
    }
    totals.clear();
    frames = 0;
    temporal_cpu_frames = 0;
    temporal_cpu_acquire_ms = temporal_cpu_recording_ms = 0;
}

} // namespace Vulkan
