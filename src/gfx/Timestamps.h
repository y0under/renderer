#pragma once

#include <vulkan/vulkan.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace gfx {

enum class Stage : uint32_t {
  total, geometry, paint, gradient, tensor, attributes, noise, height, compose, display, count
};
inline constexpr std::array<std::string_view, static_cast<uint32_t>(Stage::count)> stage_names{
    "gpu_total", "geometry", "paint_total", "gradient", "tensor", "attributes", "noise", "height", "compose", "display"};

struct QuerySample {
  uint64_t ticks;
  uint64_t available;
};

struct Measurement {
  double ms{};
  std::string_view reason;
  bool available() const { return reason.empty(); }
};

inline Measurement elapsed(QuerySample begin, QuerySample end, uint32_t bits, double period_ns,
                           double upper_bound_ms) {
  if (bits == 0 || bits > 64 || !(period_ns > 0)) return {0, "timestamp_unsupported"};
  if (!begin.available || !end.available) return {0, "not_ready"};
  // Wall time between recording and collection bounds the GPU interval.
  if (upper_bound_ms >= std::ldexp(period_ns, int(bits)) / 1e6) return {0, "wrap_ambiguous"};
  uint64_t delta = end.ticks - begin.ticks;
  if (bits < 64) delta &= (uint64_t{1} << bits) - 1;
  if (delta == 0) return {0, "below_resolution"};
  return {double(delta) * period_ns / 1e6, {}};
}

// A non-owning view onto a fenced frame slot's query pairs.
struct Timestamps {
  static constexpr uint32_t count = 2 * stage_names.size();
  VkQueryPool pool{};
  uint32_t base{};

  void reset(VkCommandBuffer cb) const {
    if (pool) vkCmdResetQueryPool(cb, pool, base, count);
  }
  void begin(VkCommandBuffer cb, Stage stage) const {
    if (pool) vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, pool, base + 2 * uint32_t(stage));
  }
  void end(VkCommandBuffer cb, Stage stage) const {
    if (pool) vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool, base + 2 * uint32_t(stage) + 1);
  }
};

} // namespace gfx
