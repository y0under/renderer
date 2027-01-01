#include "gfx/DescriptorSets.h"

#include "gfx/Check.h"
#include "gfx/Context.h"

namespace gfx {

void DescriptorSets::init(Context const& ctx, uint32_t slots, VkDescriptorType type,
                          uint32_t binding_count, VkShaderStageFlags stages) {
  std::vector<VkDescriptorSetLayoutBinding> bindings(binding_count);
  for (uint32_t i = 0; i < binding_count; ++i) {
    bindings[i] = {i, type, 1, stages, nullptr};
  }
  VkDescriptorSetLayoutCreateInfo layout{};
  layout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  layout.bindingCount = binding_count;
  layout.pBindings = bindings.data();
  check_result(vkCreateDescriptorSetLayout(ctx.device(), &layout, nullptr, &layout_), "vkCreateDescriptorSetLayout");

  VkDescriptorPoolSize size{type, slots * binding_count};
  VkDescriptorPoolCreateInfo pool{};
  pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool.maxSets = slots;
  pool.poolSizeCount = 1;
  pool.pPoolSizes = &size;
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
