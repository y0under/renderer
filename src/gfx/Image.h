#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <initializer_list>

namespace gfx {

class Context;

struct ImageFormat {
  char const* name;
  char const* dtype;
  uint32_t channels;
  uint32_t bytes; // Per pixel, including all channels
};
ImageFormat image_format(VkFormat format);

class Image {
public:
  Image() = default;
  ~Image();

  Image(Image const&) = delete;
  Image& operator=(Image const&) = delete;

  Image(Image&& other) noexcept;
  Image& operator=(Image&& other) noexcept;

  static VkFormat choose_format(Context const& ctx, VkExtent2D extent, VkImageUsageFlags usage,
                                std::initializer_list<VkFormat> candidates);

  void init_2d(Context const& ctx,
               VkExtent2D extent,
               VkFormat format,
               VkImageUsageFlags usage,
               VkImageAspectFlags aspect);

  void shutdown(Context const& ctx);

  VkImage image() const { return image_; }
  VkImageView view() const { return view_; }
  VkFormat format() const { return format_; }
  VkExtent2D extent() const { return extent_; }
  VkDeviceSize allocation_size() const { return allocation_size_; }
  VkImageAspectFlags aspect() const { return aspect_; }
  VkImageLayout read_layout() const {
    return aspect_ & VK_IMAGE_ASPECT_DEPTH_BIT ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                                               : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  }

private:
  VkImage image_ = VK_NULL_HANDLE;
  VkDeviceMemory memory_ = VK_NULL_HANDLE;
  VkImageView view_ = VK_NULL_HANDLE;

  VkFormat format_ = VK_FORMAT_UNDEFINED;
  VkExtent2D extent_{};
  VkDeviceSize allocation_size_ = 0;
  VkImageAspectFlags aspect_ = 0;
};

} // namespace gfx
