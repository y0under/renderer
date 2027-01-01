#include "gfx/Readback.h"

#include "gfx/Context.h"

#include <stdexcept>

namespace gfx {

void Readback::record(Context const& ctx, VkCommandBuffer cb, std::span<Image const* const> images) {
  regions_.clear();
  size_ = 0;
  for (auto const* image : images) {
    auto const extent = image->extent();
    auto const size = size_t(extent.width) * extent.height * image_format(image->format()).bytes;
    size_ = (size_ + 15) & ~size_t(15); // Align even after an odd number of D16 texels.
    regions_.push_back({extent, image->format(), size_, size});
    size_ += size;
  }
  if (!size_) return;
  if (buffer_.size() < size_) {
    buffer_.shutdown(ctx);
    buffer_.init(ctx, size_, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  }

  VkPipelineStageFlags readers = VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT;
  if (ctx.graphics_supports_compute()) readers |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
  std::vector<VkImageMemoryBarrier> barriers;
  for (auto const* image : images) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.oldLayout = image->read_layout();
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image->image();
    b.subresourceRange = {image->aspect(), 0, 1, 0, 1};
    barriers.push_back(b);
  }
  auto const count = static_cast<uint32_t>(barriers.size());
  vkCmdPipelineBarrier(cb, readers, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, count, barriers.data());
  for (size_t i = 0; i < images.size(); ++i) {
    auto& b = barriers[i];
    auto const& region = regions_[i];
    VkBufferImageCopy copy{};
    copy.bufferOffset = region.offset;
    copy.imageSubresource = {b.subresourceRange.aspectMask, 0, 0, 1};
    copy.imageExtent = {region.extent.width, region.extent.height, 1};
    vkCmdCopyImageToBuffer(cb, b.image, b.newLayout, buffer_.handle(), 1, &copy);
    b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    std::swap(b.oldLayout, b.newLayout);
  }
  VkBufferMemoryBarrier host{};
  host.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
  host.srcQueueFamilyIndex = host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  host.buffer = buffer_.handle();
  host.size = size_;
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, readers | VK_PIPELINE_STAGE_HOST_BIT,
                       0, 0, nullptr, 1, &host, count, barriers.data());
}

std::vector<std::byte> Readback::download(Context const& ctx) const {
  std::vector<std::byte> data(size_);
  if (size_) buffer_.download(ctx, data.data(), size_);
  return data;
}

PixelPlane Readback::plane(std::span<std::byte const> data, size_t index) const {
  auto const& r = regions_.at(index);
  if (data.size() != size_) throw std::invalid_argument("Readback data size mismatch");
  return {r.extent, r.format, data.subspan(r.offset, r.size)};
}

void Readback::shutdown(Context const& ctx) {
  buffer_.shutdown(ctx);
  regions_.clear();
  size_ = 0;
}

} // namespace gfx
