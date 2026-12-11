// shadPS4's emulator settings as the video core uses them: fixed for Alienation. Only developer
// diagnostics that do not change the rendering are read from the environment (docs/GRAPHICS.md).
#pragma once
#include <cstdlib>
#include <string>
#include "common/types.h"

enum GpuReadbacksMode : int { Disabled, Relaxed, Precise };

class EmulatorSettingsImpl {
public:
    static EmulatorSettingsImpl* GetInstance() { static EmulatorSettingsImpl s; return &s; }
    static bool Flag(const char* name) {
        const char* v = std::getenv(name);
        return v && v[0] == '1';
    }
    s32 GetGpuId() { return -1; }
    u32 GetInternalScreenWidth() { return internal_width; }
    u32 GetInternalScreenHeight() { return internal_height; }
    void SetInternalScreenSize(u32 width, u32 height) {
        if (width != 0 && height != 0) {
            internal_width = width;
            internal_height = height;
        }
    }
    u32 GetReadbacksMode() { return GpuReadbacksMode::Relaxed; }
    u32 GetVblankFrequency() const { return vblank_hz; }
    void SetVblankFrequency(u32 hz) { vblank_hz = hz == 120 ? 120 : 60; }
    u32 GetFrameLimit() { return 0; }
    // tw: on for Tearaway. Reads the SRT walker cannot flatten (Phi offsets: ~90k in 4 minutes) and ADDR64 buffer
    // loads (skinning matrices) need the BDA page table; without it they read flatbuf dword 0.
    bool IsDirectMemoryAccessEnabled() { return true; }
    bool IsDumpShaders() { static const bool value = Flag("ALN_DUMP_SHADERS"); return value; }
    bool IsHdrAllowed() { return false; }
    bool IsNullGPU() { return false; }
    bool IsPatchShaders() { return false; }
    bool IsPipelineCacheArchived() { return false; }
    bool IsPipelineCacheEnabled() { return true; }
    // Linear images the GPU wrote are copied back for the CPU: without it some surfaces stay black.
    bool IsReadbackLinearImagesEnabled() { return true; }
    bool IsRenderdocEnabled() { return false; }
    bool IsShaderCollect() { return false; }
    bool IsUserfaultfdTracking() { return false; }
    bool IsVkCrashDiagnosticEnabled() { static const bool value = Flag("ALN_VK_CRASH_DIAGNOSTIC"); return value; }
    bool IsVkGuestMarkersEnabled() { static const bool value = Flag("ALN_VK_MARKERS"); return value; }
    bool IsVkHostMarkersEnabled() { static const bool value = Flag("ALN_VK_MARKERS"); return value; }
    bool IsVkValidationCoreEnabled() { return true; }
    bool IsVkValidationEnabled() { static const bool value = Flag("ALN_VK_VALIDATION"); return value; }
    bool IsVkValidationGpuEnabled() { return false; }
    bool IsVkValidationSyncEnabled() { static const bool value = Flag("ALN_VK_VALIDATION_SYNC"); return value; }

private:
    u32 vblank_hz = 60;
    u32 internal_width = 1920, internal_height = 1080;
};
#define EmulatorSettings (*EmulatorSettingsImpl::GetInstance())
