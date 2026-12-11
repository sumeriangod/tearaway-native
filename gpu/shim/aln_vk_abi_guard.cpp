// aln: see aln_vk_abi_guard.h.
#include "aln_vk_abi_guard.h"
#include "video_core/renderer_vulkan/vk_common.h"

namespace Vulkan {
#ifdef _WIN32
namespace {
// Each Wrapped* below is a Windows x64 function (what the dispatcher calls). It calls a sysv_abi relay, and under
// SysV rdi, rsi and xmm6-xmm15 are caller-saved: the compiler must save them in the wrapper and restore them after the
// relay returns, so a driver that clobbers them can no longer reach the caller. noinline keeps that call real.
#define ALN_RELAY __attribute__((sysv_abi, noinline))

PFN_vkGetPipelineKeyKHR real_get_key;
PFN_vkCreatePipelineBinariesKHR real_create;
PFN_vkGetPipelineBinaryDataKHR real_get_data;
PFN_vkReleaseCapturedPipelineDataKHR real_release;
PFN_vkDestroyPipelineBinaryKHR real_destroy;

ALN_RELAY VkResult RelayGetKey(VkDevice d, const VkPipelineCreateInfoKHR* info, VkPipelineBinaryKeyKHR* key) {
    return real_get_key(d, info, key);
}
VkResult VKAPI_CALL WrappedGetKey(VkDevice d, const VkPipelineCreateInfoKHR* info, VkPipelineBinaryKeyKHR* key) {
    return RelayGetKey(d, info, key);
}
ALN_RELAY VkResult RelayCreate(VkDevice d, const VkPipelineBinaryCreateInfoKHR* info,
                               const VkAllocationCallbacks* allocator, VkPipelineBinaryHandlesInfoKHR* out) {
    return real_create(d, info, allocator, out);
}
VkResult VKAPI_CALL WrappedCreate(VkDevice d, const VkPipelineBinaryCreateInfoKHR* info,
                                  const VkAllocationCallbacks* allocator, VkPipelineBinaryHandlesInfoKHR* out) {
    return RelayCreate(d, info, allocator, out);
}
ALN_RELAY VkResult RelayGetData(VkDevice d, const VkPipelineBinaryDataInfoKHR* info, VkPipelineBinaryKeyKHR* key,
                                size_t* size, void* data) {
    return real_get_data(d, info, key, size, data);
}
VkResult VKAPI_CALL WrappedGetData(VkDevice d, const VkPipelineBinaryDataInfoKHR* info, VkPipelineBinaryKeyKHR* key,
                                   size_t* size, void* data) {
    return RelayGetData(d, info, key, size, data);
}
ALN_RELAY VkResult RelayRelease(VkDevice d, const VkReleaseCapturedPipelineDataInfoKHR* info,
                                const VkAllocationCallbacks* allocator) {
    return real_release(d, info, allocator);
}
VkResult VKAPI_CALL WrappedRelease(VkDevice d, const VkReleaseCapturedPipelineDataInfoKHR* info,
                                   const VkAllocationCallbacks* allocator) {
    return RelayRelease(d, info, allocator);
}
ALN_RELAY void RelayDestroy(VkDevice d, VkPipelineBinaryKHR binary, const VkAllocationCallbacks* allocator) {
    real_destroy(d, binary, allocator);
}
void VKAPI_CALL WrappedDestroy(VkDevice d, VkPipelineBinaryKHR binary, const VkAllocationCallbacks* allocator) {
    RelayDestroy(d, binary, allocator);
}

template <typename Function>
void Guard(Function& entry, Function& real, Function wrapped) {
    if (!entry || entry == wrapped) return;
    real = entry;
    entry = wrapped;
}
} // namespace

void GuardPipelineBinaryAbi() {
    auto& dispatch = VULKAN_HPP_DEFAULT_DISPATCHER;
    Guard(dispatch.vkGetPipelineKeyKHR, real_get_key, &WrappedGetKey);
    Guard(dispatch.vkCreatePipelineBinariesKHR, real_create, &WrappedCreate);
    Guard(dispatch.vkGetPipelineBinaryDataKHR, real_get_data, &WrappedGetData);
    Guard(dispatch.vkReleaseCapturedPipelineDataKHR, real_release, &WrappedRelease);
    Guard(dispatch.vkDestroyPipelineBinaryKHR, real_destroy, &WrappedDestroy);
}
#else
void GuardPipelineBinaryAbi() {}
#endif
} // namespace Vulkan
