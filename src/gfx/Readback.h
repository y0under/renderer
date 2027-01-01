#pragma once

#include "gfx/Buffer.h"
#include "gfx/Image.h"

#include <cstring>
#include <span>
#include <stdexcept>
#include <vector>

#include <glm/glm.hpp>
#include <glm/packing.hpp>

namespace gfx {

struct PixelPlane {
  VkExtent2D extent;
  VkFormat format;
  std::span<std::byte const> bytes;

  template<typename T>
  T read(size_t pixel) const {
    if (pixel >= bytes.size() / sizeof(T)) throw std::out_of_range("Pixel index");
    T value;
    std::memcpy(&value, bytes.data() + pixel * sizeof(T), sizeof(T));
    return value;
  }

  glm::vec4 rgba(size_t pixel) const {
    if (format == VK_FORMAT_R32G32B32A32_SFLOAT) return read<glm::vec4>(pixel);
    if (format != VK_FORMAT_R16G16B16A16_SFLOAT) throw std::invalid_argument("Expected RGBA");
    auto const halves = read<glm::uvec2>(pixel);
    return {glm::unpackHalf2x16(halves.x), glm::unpackHalf2x16(halves.y)};
  }
};

// A transfer belongs to one frame slot. Access its pixels only after the fence.
class Readback {
public:
  void record(Context const& ctx, VkCommandBuffer cb, std::span<Image const* const> images);
  std::vector<std::byte> download(Context const& ctx) const;
  PixelPlane plane(std::span<std::byte const> data, size_t index) const;
  void shutdown(Context const& ctx);

private:
  struct Region {
    VkExtent2D extent;
    VkFormat format;
    size_t offset, size;
  };
  std::vector<Region> regions_;
  size_t size_{};
  Buffer buffer_;
};

} // namespace gfx
