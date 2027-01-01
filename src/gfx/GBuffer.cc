#include "gfx/GBuffer.h"

#include "gfx/Context.h"
#include "gfx/Pipeline.h"

#include <cstdio>
#include <stdexcept>

namespace gfx {

namespace {

constexpr auto common = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
constexpr auto color_usage = common | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
constexpr auto depth_usage = common | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;

void log_format(Context const& ctx, char const* name, VkFormat format) {
  VkFormatProperties p{};
  vkGetPhysicalDeviceFormatProperties(ctx.physical_device(), format, &p);
  auto const features = p.optimalTilingFeatures;
  std::fprintf(stderr, "[G-buffer] %s format=%d optimal=0x%x storage=%d linear=%d\n",
               name, format, features, !!(features & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT),
               !!(features & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT));
}

} // namespace

GBuffer::Formats GBuffer::choose_formats(Context const& ctx, VkExtent2D extent) {
  VkPhysicalDeviceProperties props{};
  vkGetPhysicalDeviceProperties(ctx.physical_device(), &props);
  auto const& l = props.limits;
  std::fprintf(stderr, "[G-buffer] %ux%u maxColors=%u max2D=%u pushBytes=%u uboAlign=%llu "
               "samplers/stage=%u sampledImages/stage=%u workgroup=%ux%ux%u invocations=%u\n",
               extent.width, extent.height, l.maxColorAttachments, l.maxImageDimension2D,
               l.maxPushConstantsSize, static_cast<unsigned long long>(l.minUniformBufferOffsetAlignment),
               l.maxPerStageDescriptorSamplers, l.maxPerStageDescriptorSampledImages,
               l.maxComputeWorkGroupSize[0], l.maxComputeWorkGroupSize[1], l.maxComputeWorkGroupSize[2],
               l.maxComputeWorkGroupInvocations);
  Formats f{};
  if (l.maxColorAttachments < f.colors.size() || l.maxPerStageDescriptorSamplers < count + 1 ||
      l.maxPerStageDescriptorSampledImages < count + 1) {
    throw std::runtime_error("Display requires four color attachments and six sampled images");
  }

  f.colors[color] = f.colors[normal] = Image::choose_format(ctx, extent, color_usage,
      {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT});
  f.colors[motion] = Image::choose_format(ctx, extent, color_usage, {VK_FORMAT_R32G32_SFLOAT});
  f.colors[id] = Image::choose_format(ctx, extent, color_usage, {VK_FORMAT_R32_UINT});
  f.depth = Image::choose_format(ctx, extent, depth_usage, {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM});
  log_format(ctx, "color/normal", f.colors[color]);
  log_format(ctx, "motion", f.colors[motion]);
  log_format(ctx, "id", f.colors[id]);
  log_format(ctx, "depth", f.depth);
  return f;
}

void GBuffer::init(Context const& ctx, VkExtent2D extent, Formats const& f, Pipeline const& pipeline) {
  std::array<VkImageView, count> views{};
  for (size_t i = 0; i < f.colors.size(); ++i) {
    images_[i].init_2d(ctx, extent, f.colors[i], color_usage, VK_IMAGE_ASPECT_COLOR_BIT);
    views[i] = images_[i].view();
  }
  images_[depth].init_2d(ctx, extent, f.depth, depth_usage, VK_IMAGE_ASPECT_DEPTH_BIT);
  views[depth] = images_[depth].view();
  framebuffer_ = pipeline.create_framebuffer(ctx, extent, views);
}

void GBuffer::shutdown(Context const& ctx) {
  if (framebuffer_) {
    vkDestroyFramebuffer(ctx.device(), framebuffer_, nullptr);
    framebuffer_ = VK_NULL_HANDLE;
  }
  for (auto& image : images_) {
    image.shutdown(ctx);
  }
}

} // namespace gfx
