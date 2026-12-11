// aln: NVIDIA's Windows driver (seen on 621.47) returns from vkGetPipelineKeyKHR with the low half of rdi cleared, a
// register the Windows x64 ABI says the callee keeps. The caller's stack-protector check then reads through rdi and the
// process dies during graphics initialization. GuardPipelineBinaryAbi, called right after
// VULKAN_HPP_DEFAULT_DISPATCHER.init(device), routes the VK_KHR_pipeline_binary entry points through wrappers that keep
// those registers whatever the driver does. No effect outside Windows or when the extension's entry points are null.
#pragma once

namespace Vulkan {
void GuardPipelineBinaryAbi();
}
