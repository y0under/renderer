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
  copy_.init(ctx, "copy.comp", slots, 1, 1);
  for (uint32_t i = 0; i < slots; ++i) {
    auto const& g = geometry.targets(i);
    auto& maps = slots_[i].maps;
    create_map(ctx, maps[result], g.extent(), VK_FORMAT_R16G16B16A16_SFLOAT);
    copy_.bind(ctx, i, sampler, {&g.image(GBuffer::color)}, {&maps[result]});
  }
}

void OilPass::record(VkCommandBuffer cb, uint32_t slot) const {
  if (!slots_.empty()) copy_.record(cb, slot);
}

void OilPass::shutdown(Context const& ctx) {
  copy_.shutdown(ctx);
  for (auto& slot : slots_) {
    for (auto& image : slot.maps) image.shutdown(ctx);
  }
  slots_.clear();
}

} // namespace gfx
