#pragma once

#include <vulkan/vulkan.h>

#include <span>
#include <string>

namespace gfx {

class Context;
enum class Pass { preview, geometry, display };

class Pipeline {
public:
  Pipeline() = default;
  ~Pipeline();

  Pipeline(Pipeline const&) = delete;
  Pipeline& operator=(Pipeline const&) = delete;

  Pipeline(Pipeline&& other) noexcept;
  Pipeline& operator=(Pipeline&& other) noexcept;

  void init(Context const& ctx, Pass pass, std::span<VkFormat const> colors,
            VkFormat depth = VK_FORMAT_UNDEFINED, VkDescriptorSetLayout descriptors = VK_NULL_HANDLE);
  VkFramebuffer create_framebuffer(Context const& ctx, VkExtent2D extent,
                                   std::span<VkImageView const> views) const;
  void begin(VkCommandBuffer cb, VkFramebuffer fb, VkExtent2D extent,
             std::span<VkClearValue const> clears) const;
  void shutdown(Context const& ctx);

  VkRenderPass render_pass() const { return render_pass_; }
  VkPipeline pipeline() const { return pipeline_; }
  VkPipelineLayout pipeline_layout() const { return pipeline_layout_; }

private:
  VkShaderModule create_shader_module(Context const& ctx, std::string const& path);

private:
  VkRenderPass render_pass_ = VK_NULL_HANDLE;
  VkPipelineLayout pipeline_layout_ = VK_NULL_HANDLE;
  VkPipeline pipeline_ = VK_NULL_HANDLE;
};

} // namespace gfx
