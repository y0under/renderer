#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <span>
#include <vector>

namespace gfx {

class Context;

// One set per frame slot, with consecutive single-element bindings.
class DescriptorSets {
public:
  DescriptorSets() = default;
  DescriptorSets(DescriptorSets const&) = delete;
  DescriptorSets& operator=(DescriptorSets const&) = delete;

  void init(Context const& ctx, uint32_t slots, VkDescriptorType type,
            uint32_t binding_count, VkShaderStageFlags stages);
  void init(Context const& ctx, uint32_t slots, std::span<VkDescriptorType const> types,
            VkShaderStageFlags stages);
  void shutdown(Context const& ctx);

  VkDescriptorSetLayout layout() const { return layout_; }
  VkDescriptorSet at(uint32_t slot) const { return sets_.at(slot); }

private:
  VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets_;
};

} // namespace gfx
