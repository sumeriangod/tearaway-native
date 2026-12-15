// Interface agreement between the stage that writes fragment shader inputs and the fragment shader
// (ALN-VUK9PE): both sides take the NVIDIA clip-distance emulation decision from the production rule.
#include <cstdio>
#include <cstring>
#include <functional>
#include <utility>
#include <tsl/robin_map.h>

#include "shader_recompiler/runtime_info.h"
#include "shader_recompiler/specialization.h"
#include "video_core/renderer_vulkan/vk_graphics_pipeline.h"
#include "video_core/renderer_vulkan/vk_shader_recipes.h"

extern "C" {
std::uint64_t runtime_disabled_optimizations = 0;
}

namespace {

using namespace Shader;

int g_checks = 0;
int g_failures = 0;

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(condition)) {                                                                        \
            ++g_failures;                                                                          \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                      \
        }                                                                                          \
    } while (0)

#ifdef _WIN64
// The warm-up workers copy the key before it is moved again by the robin map.
// Both the disk filename and the live lookup hash all bytes of the key.
void TestWarmPipelineKeyCopies() {
    using Key = Vulkan::GraphicsPipelineKey;
    tsl::robin_map<Key, unsigned> pipelines;
    for (unsigned i = 1; i <= 1243; ++i) {
        Key key{};
        key.stage_hashes[0] = i;
        key.motion_vectors = i & 1;
        Key copy{};
        std::memset(&copy, 0xa5, sizeof(copy));
        copy = key;
        CHECK(copy == key);
        CHECK(std::hash<Key>{}(copy) == std::hash<Key>{}(key));
        pipelines.try_emplace(copy, i);
    }
    for (unsigned i = 1; i <= 1243; ++i) {
        Key key{};
        key.stage_hashes[0] = i;
        key.motion_vectors = i & 1;
        const auto it = pipelines.find(key);
        CHECK(it != pipelines.end() && it->second == i);
    }
}

#endif

// The stage whose outputs the fragment shader reads, as the recompiler compiles it.
std::pair<HwStage, SwStage> FragmentInputWriter(bool tessellation, bool geometry) {
    if (geometry) {
        return {HwStage::Geometry, SwStage::Geometry};
    }
    return {HwStage::Vertex, tessellation ? SwStage::TessellationEval : SwStage::Vertex};
}

bool FragmentReads(bool tessellation, bool geometry, bool needs_emulation) {
    return EmulatesClipDistances(HwStage::Vertex, HardwareVsProgram(tessellation, geometry), needs_emulation);
}

void TestEveryStageConfigurationAgrees() {
    for (const bool needs_emulation : {false, true}) {
        for (const bool tessellation : {false, true}) {
            for (const bool geometry : {false, true}) {
                const auto [hw, sw] = FragmentInputWriter(tessellation, geometry);
                CHECK(FragmentReads(tessellation, geometry, needs_emulation) ==
                      EmulatesClipDistances(hw, sw, needs_emulation));
            }
        }
    }
}

// The decal pipeline shot impacts draw on NVIDIA: ES + GS, with clip_distance_enable left set by an
// earlier draw. The geometry shader writes its parameters from location 0 and the real ClipDistance
// built-in; a fragment shader shifted by one location read the wrong parameters, discarded on them
// and read a location nothing wrote.
void TestGeometryPipelinesDoNotShiftFragmentInputs() {
    CHECK(!FragmentReads(false, true, true));
    CHECK(!FragmentReads(true, true, true));
    CHECK(!EmulatesClipDistances(HwStage::Geometry, SwStage::Geometry, true));
    CHECK(!EmulatesClipDistances(HwStage::Export, SwStage::Vertex, true));
}

void TestTessellationDoesNotShiftFragmentInputs() {
    CHECK(!FragmentReads(true, false, true));
    CHECK(!EmulatesClipDistances(HwStage::Vertex, SwStage::TessellationEval, true));
}

void TestVertexPipelinesStillEmulateOnlyWhereNeeded() {
    CHECK(FragmentReads(false, false, true));
    CHECK(EmulatesClipDistances(HwStage::Vertex, SwStage::Vertex, true));
    CHECK(!FragmentReads(false, false, false));
    CHECK(!EmulatesClipDistances(HwStage::Vertex, SwStage::Vertex, false));
}

// Pipelines without a pixel shader decide their discard-only fragment shader from their own registers
// under the same rule; before, they reused whatever fragment state the previous draw had left.
void TestFragmentDecisionFollowsOwnRegisters() {
    for (const bool tessellation : {false, true}) {
        for (const bool geometry : {false, true}) {
            const bool vertex_writes = FragmentReads(tessellation, geometry, true);
            for (const bool clip : {false, true}) {
                for (const bool user_planes : {false, true}) {
                    CHECK(FragmentClipDistanceEmulation(tessellation, geometry, clip, user_planes, true) ==
                          (vertex_writes && (clip || user_planes)));
                    CHECK(!FragmentClipDistanceEmulation(tessellation, geometry, clip, user_planes, false));
                }
            }
        }
    }
    CHECK(FragmentClipDistanceEmulation(false, false, true, false, true));
    CHECK(!FragmentClipDistanceEmulation(false, true, true, false, true));
    CHECK(!FragmentClipDistanceEmulation(true, false, false, true, true));
}

void TestHardwareVsProgram() {
    CHECK(HardwareVsProgram(false, false) == SwStage::Vertex);
    CHECK(HardwareVsProgram(true, false) == SwStage::TessellationEval);
    CHECK(HardwareVsProgram(false, true) == SwStage::Geometry);
    CHECK(HardwareVsProgram(true, true) == SwStage::Geometry);
}

void TestRecordedClipInputsMatchLocalDraws() {
    using Vulkan::ShaderRecipes::AdaptFragmentClipDistance;
    for (const u32 inputs : {0u, 4u, 7u}) {
        RuntimeInfo live{};
        live.Initialize(HwStage::Fragment, SwStage::Fragment);
        live.hw.fs.num_inputs = inputs;
        live.hw.fs.motion_vectors = true;
        live.hw.fs.inputs[0].param_index = 3;
        for (const bool first : {true, false}) {
            auto runtime = live;
            runtime.hw.fs.clip_distance_emulation = true;
            auto lookup = runtime;
            lookup.hw.fs.num_inputs += first ? 1 : 0;
            const auto recorded = runtime;
            const auto recorded_key = lookup;
            CHECK(!AdaptFragmentClipDistance(runtime, lookup, true));
            CHECK(runtime == recorded && lookup == recorded_key);
            CHECK(AdaptFragmentClipDistance(runtime, lookup, false));
            CHECK(runtime == live && lookup == live);
            CHECK(!AdaptFragmentClipDistance(runtime, lookup, false));
            CHECK(!AdaptFragmentClipDistance(runtime, lookup, true));
            CHECK(runtime == live && lookup == live);
        }
    }
    for (const auto& [hw, sw] : {std::pair{HwStage::Vertex, SwStage::Vertex},
                                 std::pair{HwStage::Geometry, SwStage::Geometry},
                                 std::pair{HwStage::Compute, SwStage::Compute}}) {
        RuntimeInfo runtime{};
        runtime.Initialize(hw, sw);
        auto lookup = runtime;
        CHECK(!AdaptFragmentClipDistance(runtime, lookup, false));
    }
}

void TestNativeFragmentEquivalence() {
    Vulkan::ShaderRecipes::NativeFragments fragments;
    const std::vector<u8> spec{1, 0, 3};
    const std::vector<u32> spirv{0x07230203, 7};
    // The catalog orders filenames lexically. Prefer slot 2 even if 10 arrived first.
    fragments.Add(1, 10, 110, spec, spirv, true);
    fragments.Add(1, 2, 102, spec, spirv, false);
    fragments.Add(1, 8, 108, spec, spirv, true);
    // Resource layout, generated code and source program must all agree.
    fragments.Add(1, 1, 101, {1, 0, 4}, spirv, true);
    fragments.Add(1, 0, 100, spec, {0x07230203, 8}, true);
    fragments.Add(2, 0, 200, spec, spirv, true);
    fragments.Add(3, 0, 300, spec, spirv, false);
    fragments.Add(3, 1, 301, spec, spirv, false);
    fragments.Add(4, 0, 400, spec, {}, true);
    fragments.Add(4, 1, 401, spec, {}, true);
    const auto slots = fragments.Equivalents();
    CHECK(slots.size() == 3);
    CHECK(slots.contains(102) && slots.at(102) == 102);
    CHECK(slots.contains(108) && slots.at(108) == 102);
    CHECK(slots.contains(110) && slots.at(110) == 102);
}

void TestGeometryBindingsAfterAnExportShader() {
    Info info{};
    info.hw_stage = HwStage::Geometry;
    info.sw_stage = SwStage::Geometry;
    RuntimeInfo runtime{};
    runtime.Initialize(info.hw_stage, info.sw_stage);
    const Profile profile{};
    const Backend::Bindings first{.unified = 29};
    const Backend::Bindings next{.unified = 30};
    const auto specialize = [&](Backend::Bindings start) {
        return StageSpecialization(info, runtime, profile, start);
    };

    CHECK(specialize(first) == specialize(next));
    info.buffers.push_back({.buffer_type = BufferType::Flatbuf});
    const auto with_flatbuf = specialize(first);
    CHECK(with_flatbuf.bitset.none());
    CHECK(with_flatbuf == specialize(first));
    CHECK(with_flatbuf != specialize(next));

    info.buffers.clear();
    info.ud_mask.Set(IR::ScalarReg::S0);
    CHECK(specialize({.user_data = 4}) != specialize({.user_data = 8}));
}

} // namespace

int main() {
#ifdef _WIN64
    TestWarmPipelineKeyCopies();
#endif
    TestEveryStageConfigurationAgrees();
    TestGeometryPipelinesDoNotShiftFragmentInputs();
    TestTessellationDoesNotShiftFragmentInputs();
    TestVertexPipelinesStillEmulateOnlyWhereNeeded();
    TestFragmentDecisionFollowsOwnRegisters();
    TestHardwareVsProgram();
    TestRecordedClipInputsMatchLocalDraws();
    TestNativeFragmentEquivalence();
    TestGeometryBindingsAfterAnExportShader();
    std::printf("shader interface tests: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
