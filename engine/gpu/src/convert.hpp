#pragma once
// Translation between the types of this module and those of NRI. Private to the module.
#include <NRI.h>

#include <Extensions/NRIDeviceCreation.h>
#include <Extensions/NRIHelper.h>
#include <Extensions/NRIMeshShader.h>
#include <Extensions/NRISwapChain.h>
#include <Extensions/NRIWrapperVK.h>

#include "maze/gpu/types.hpp"

namespace maze::gpu {

nri::Format to_nri(Format format);
nri::CompareOp to_nri(Compare compare);
nri::StageBits to_nri(ShaderStage stage);
nri::DescriptorType to_nri(BindingType type);
nri::Topology to_nri(Topology topology);
nri::ColorAttachmentDesc to_nri(const ColorTargetDesc& target);

nri::AccessLayoutStage to_nri(State state, const TextureDesc& texture);
nri::AccessStage to_nri(State state);  // buffers
const char* to_string(nri::Result result);

// The state in which a resource with this usage waits for its users.
State resting_state(BufferUsage usage);
State resting_state(TextureUsage usage);
bool writes(State state);

}  // namespace maze::gpu
