#include "gfx/DescriptorSets.h"

#include "gfx/Check.h"
#include "gfx/Context.h"

#include <algorithm>

namespace gfx {

void DescriptorSets::init(Context const& ctx, uint32_t slots, VkDescriptorType type,
                          uint32_t binding_count, VkShaderStageFlags stages) {
  init(ctx, slots, std::vector<VkDescriptorType>(binding_count, type), stages);
}

void DescriptorSets::init(Context const& ctx, uint32_t slots, std::span<VkDescriptorType const> types,
                          VkShaderStageFlags stages) {
  std::vector<VkDescriptorSetLayoutBinding> bindings(types.size());
  std::vector<VkDescriptorPoolSize> sizes;
  for (uint32_t i = 0; i < types.size(); ++i) {
    bindings[i] = {i, types[i], 1, stages, nullptr};
    auto existing = std::ranges::find(sizes, types[i], &VkDescriptorPoolSize::type);
    if (existing == sizes.end()) sizes.push_back({types[i], slots});
    else existing->descriptorCount += slots;
  }
  VkDescriptorSetLayoutCreateInfo layout{};
  layout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layout.bindingCount = static_cast<uint32_t>(bindings.size());
  layout.pBindings = bindings.data();
  check_result(vkCreateDescriptorSetLayout(ctx.device(), &layout, nullptr, &layout_), "vkCreateDescriptorSetLayout");

  VkDescriptorPoolCreateInfo pool{};
  pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool.maxSets = slots;
  pool.poolSizeCount = static_cast<uint32_t>(sizes.size());
  pool.pPoolSizes = sizes.data();
  check_result(vkCreateDescriptorPool(ctx.device(), &pool, nullptr, &pool_), "vkCreateDescriptorPool");

  std::vector<VkDescriptorSetLayout> layouts(slots, layout_);
  VkDescriptorSetAllocateInfo alloc{};
  alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
  alloc.descriptorPool = pool_;
  alloc.descriptorSetCount = slots;
  alloc.pSetLayouts = layouts.data();
  sets_.resize(slots);
  check_result(vkAllocateDescriptorSets(ctx.device(), &alloc, sets_.data()), "vkAllocateDescriptorSets");
}

void DescriptorSets::shutdown(Context const& ctx) {
  sets_.clear();
  vkDestroyDescriptorPool(ctx.device(), pool_, nullptr);
  vkDestroyDescriptorSetLayout(ctx.device(), layout_, nullptr);
  pool_ = VK_NULL_HANDLE;
  layout_ = VK_NULL_HANDLE;
}

} // namespace gfx
