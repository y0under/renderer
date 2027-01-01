#include "gfx/OilPass.h"

#include "gfx/Context.h"

#include <cstdio>
#include <stdexcept>

namespace gfx {

namespace {

void create_map(Context const& ctx, Image& image, VkExtent2D extent, VkFormat format) {
  constexpr VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  Image::choose_format(ctx, extent, usage, {format});
  image.init_2d(ctx, extent, format, usage, VK_IMAGE_ASPECT_COLOR_BIT);
}

} // namespace

void OilPass::init(Context const& ctx, GeometryPass const& geometry, uint32_t slots, VkSampler sampler,
                   Method method) {
  method_ = method;
  if (method == Method::geometry) return;
  if (!ctx.graphics_supports_compute()) {
    throw std::runtime_error("Compute is unavailable on the graphics queue. Use --view color");
  }
  VkPhysicalDeviceProperties p{};
  vkGetPhysicalDeviceProperties(ctx.physical_device(), &p);
  auto const& limits = p.limits;
  std::fprintf(stderr, "[oil] storageImages/stage=%u groups=%ux%u\n", limits.maxPerStageDescriptorStorageImages,
               limits.maxComputeWorkGroupCount[0], limits.maxComputeWorkGroupCount[1]);

  slots_.resize(slots);
  if (method == Method::copy) {
    copy_.init(ctx, "copy.comp", slots, 1, 1);
  } else {
    gradient_.init(ctx, "gradient.comp", slots, 2, 1);
    tensor_.init(ctx, "tensor.comp", slots, 2, 1);
  }
  for (uint32_t i = 0; i < slots; ++i) {
    auto const& g = geometry.targets(i);
    auto& maps = slots_[i].maps;
    if (method == Method::copy) {
      create_map(ctx, maps[result], g.extent(), VK_FORMAT_R16G16B16A16_SFLOAT);
      copy_.bind(ctx, i, sampler, {&g.image(GBuffer::color)}, {&maps[result]});
      continue;
    }
    auto const* id = &g.image(GBuffer::id);
    create_map(ctx, maps[gradient], g.extent(), VK_FORMAT_R16G16B16A16_SFLOAT);
    create_map(ctx, maps[tensor], g.extent(), VK_FORMAT_R16G16B16A16_SFLOAT);
    gradient_.bind(ctx, i, sampler, {&g.image(GBuffer::color), id}, {&maps[gradient]});
    tensor_.bind(ctx, i, sampler, {&maps[gradient], id}, {&maps[tensor]});
  }
}

void OilPass::record(VkCommandBuffer cb, uint32_t slot) const {
  if (method_ == Method::copy) copy_.record(cb, slot);
  if (method_ == Method::oil) {
    gradient_.record(cb, slot);
    tensor_.record(cb, slot);
  }
}

Image const& OilPass::display(uint32_t slot, View view) const {
  switch (view) {
  case View::gradient: return image(slot, gradient);
  case View::tensor: return image(slot, tensor);
  default: return image(slot, result);
  }
}

void OilPass::shutdown(Context const& ctx) {
  copy_.shutdown(ctx);
  gradient_.shutdown(ctx);
  tensor_.shutdown(ctx);
  for (auto& slot : slots_) {
    for (auto& image : slot.maps) image.shutdown(ctx);
  }
  slots_.clear();
}

} // namespace gfx
