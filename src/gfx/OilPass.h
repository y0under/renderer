#pragma once

#include "gfx/ComputePass.h"
#include "gfx/GeometryPass.h"
#include "gfx/OilSettings.h"
#include "gfx/Timestamps.h"
#include "gfx/View.h"

namespace gfx {

class OilPass {
public:
  enum Map : uint32_t { result, gradient, tensor, attributes, noise, height, lighting, map_count };

  void init(Context const& ctx, GeometryPass const& geometry, uint32_t slots, VkSampler sampler, Method method);
  void record(Context const& ctx, VkCommandBuffer cb, uint32_t slot, scene::Frame const& frame,
              OilSettings const& settings, Timestamps stamps = {});
  void shutdown(Context const& ctx);
  Image const& image(uint32_t slot, Map map) const { return slots_.at(slot).maps.at(map); }
  Image const& display(uint32_t slot, View view) const;

private:
  struct Slot {
    std::array<Image, map_count> maps;
    Buffer uniform;
  };
  std::vector<Slot> slots_;
  Method method_ = Method::geometry;
  ComputePass copy_;
  ComputePass gradient_, tensor_, attributes_;
  ComputePass noise_, height_, compose_;
};

} // namespace gfx
