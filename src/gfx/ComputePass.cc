#include "gfx/ComputePass.h"

#include "gfx/Buffer.h"
#include "gfx/Check.h"
#include "gfx/Context.h"
#include "gfx/Image.h"
#include "gfx/Pipeline.h"

#include <stdexcept>

namespace gfx {

namespace {
constexpr uint32_t tile = 8; // local_size_x and local_size_y in all image kernels
}

void ComputePass::init(Context const& ctx, std::string const& shader, uint32_t slots,
                       uint32_t inputs, uint32_t outputs, bool uniform) {
  if (!ctx.graphics_supports_compute()) {
    throw std::runtime_error("This display requires a graphics queue with compute support");
  }
  VkPhysicalDeviceProperties p{};
  vkGetPhysicalDeviceProperties(ctx.physical_device(), &p);
  auto const& l = p.limits;
  if (l.maxComputeWorkGroupSize[0] < tile || l.maxComputeWorkGroupSize[1] < tile ||
      l.maxComputeWorkGroupInvocations < tile * tile || inputs > l.maxPerStageDescriptorSamplers ||
      inputs > l.maxPerStageDescriptorSampledImages || outputs > l.maxPerStageDescriptorStorageImages ||
      inputs + outputs + uniform > l.maxPerStageResources) {
    throw std::runtime_error("Compute shader exceeds device limits: " + shader);
  }
  group_limit_ = {l.maxComputeWorkGroupCount[0], l.maxComputeWorkGroupCount[1]};
  inputs_ = inputs;
  outputs_ = outputs;
  uniform_ = uniform;
  dispatches_.resize(slots);
  std::vector<VkDescriptorType> bindings(inputs, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
  bindings.insert(bindings.end(), outputs, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
  if (uniform) bindings.push_back(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
  sets_.init(ctx, slots, bindings, VK_SHADER_STAGE_COMPUTE_BIT);

  VkDescriptorSetLayout const set_layout = sets_.layout();
  VkPipelineLayoutCreateInfo layout{};
  layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  layout.setLayoutCount = 1;
  layout.pSetLayouts = &set_layout;
  check_result(vkCreatePipelineLayout(ctx.device(), &layout, nullptr, &layout_), "compute layout");

  ShaderModule module(ctx, shader);
  VkComputePipelineCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
  info.layout = layout_;
  info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
  info.stage.module = module.handle();
  info.stage.pName = "main";
  check_result(vkCreateComputePipelines(ctx.device(), VK_NULL_HANDLE, 1, &info, nullptr, &pipeline_),
               "vkCreateComputePipelines");
}

void ComputePass::bind(Context const& ctx, uint32_t slot, VkSampler sampler,
                       std::initializer_list<Image const*> inputs, std::initializer_list<Image const*> outputs,
                       Buffer const* uniform) {
  if (inputs.size() != inputs_ || outputs.size() != outputs_ || !outputs_ || bool(uniform) != uniform_) {
    throw std::invalid_argument("Compute descriptor count mismatch");
  }
  auto& d = dispatches_.at(slot);
  auto const extent = (*outputs.begin())->extent();
  d.groups = {(extent.width + tile - 1) / tile, (extent.height + tile - 1) / tile};
  if (d.groups.width > group_limit_.width || d.groups.height > group_limit_.height) {
    throw std::length_error("Compute dispatch exceeds workgroup count limits");
  }

  VkWriteDescriptorSet write{};
  write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  write.dstSet = sets_.at(slot);
  write.descriptorCount = 1;
  auto bind_image = [&](Image const& image, bool storage) {
    if (image.extent().width != extent.width || image.extent().height != extent.height) {
      throw std::invalid_argument("Compute image extent mismatch");
    }
    VkDescriptorImageInfo info{storage ? VK_NULL_HANDLE : sampler, image.view(),
                               storage ? VK_IMAGE_LAYOUT_GENERAL : image.read_layout()};
    write.descriptorType = storage ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &info;
    vkUpdateDescriptorSets(ctx.device(), 1, &write, 0, nullptr);
    ++write.dstBinding;
  };
  for (auto image : inputs) bind_image(*image, false);
  d.before.clear();
  d.after.clear();
  for (auto image : outputs) {
    bind_image(*image, true);
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.image = image->image();
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    d.before.push_back(b);
    b.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.newLayout = image->read_layout();
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    d.after.push_back(b);
  }
  if (uniform) {
    VkDescriptorBufferInfo buffer{uniform->handle(), 0, uniform->size()};
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.pImageInfo = nullptr;
    write.pBufferInfo = &buffer;
    vkUpdateDescriptorSets(ctx.device(), 1, &write, 0, nullptr);
  }
}

void ComputePass::record(VkCommandBuffer cb, uint32_t slot) const {
  auto const& d = dispatches_.at(slot);
  auto const set = sets_.at(slot);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       0, 0, nullptr, 0, nullptr, outputs_, d.before.data());
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_);
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &set, 0, nullptr);
  vkCmdDispatch(cb, d.groups.width, d.groups.height, 1);
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                       0, 0, nullptr, 0, nullptr, outputs_, d.after.data());
}

void ComputePass::shutdown(Context const& ctx) {
  vkDestroyPipeline(ctx.device(), pipeline_, nullptr);
  vkDestroyPipelineLayout(ctx.device(), layout_, nullptr);
  pipeline_ = VK_NULL_HANDLE;
  layout_ = VK_NULL_HANDLE;
  dispatches_.clear();
  sets_.shutdown(ctx);
}

} // namespace gfx
