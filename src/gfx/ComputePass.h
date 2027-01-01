#pragma once

#include "gfx/DescriptorSets.h"

#include <initializer_list>
#include <string>

namespace gfx {

class Buffer;
class Image;

// Sampled inputs, write-only storage outputs, then an optional uniform buffer.
// All outputs are transient and fully overwritten once per fenced slot.
class ComputePass {
public:
  void init(Context const& ctx, std::string const& shader, uint32_t slots,
            uint32_t inputs, uint32_t outputs, bool uniform = false);
  void bind(Context const& ctx, uint32_t slot, VkSampler sampler,
            std::initializer_list<Image const*> inputs, std::initializer_list<Image const*> outputs,
            Buffer const* uniform = nullptr);
  void record(VkCommandBuffer cb, uint32_t slot) const;
  void shutdown(Context const& ctx);

private:
  struct Dispatch {
    VkExtent2D groups{};
    std::vector<VkImageMemoryBarrier> before, after;
  };

  DescriptorSets sets_;
  std::vector<Dispatch> dispatches_;
  VkPipelineLayout layout_{};
  VkPipeline pipeline_{};
  uint32_t inputs_{}, outputs_{};
  bool uniform_{};
  VkExtent2D group_limit_{};
};

} // namespace gfx
