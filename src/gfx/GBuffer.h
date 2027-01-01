#pragma once

#include "gfx/Image.h"

#include <array>

namespace gfx {

class Pipeline;

// One transient set per fenced frame slot. The order is also the display
// descriptor binding order, with depth after the four fragment outputs.
class GBuffer {
public:
  enum Attachment : uint32_t { color, normal, motion, id, depth, count };
  struct Formats {
    std::array<VkFormat, 4> colors;
    VkFormat depth;
  };

  static Formats choose_formats(Context const& ctx, VkExtent2D extent);
  void init(Context const& ctx, VkExtent2D extent, Formats const& formats, Pipeline const& pipeline);
  void shutdown(Context const& ctx);

  VkFramebuffer framebuffer() const { return framebuffer_; }
  VkExtent2D extent() const { return images_[color].extent(); }
  Image const& image(Attachment a) const { return images_.at(a); }
  static VkImageLayout read_layout(Attachment a) {
    return a == depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                      : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  }

private:
  std::array<Image, count> images_;
  VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
};

} // namespace gfx
