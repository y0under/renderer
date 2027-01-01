#pragma once

#include "gfx/ComputePass.h"
#include "gfx/GeometryPass.h"
#include "gfx/View.h"

namespace gfx {

class OilPass {
public:
  enum Map : uint32_t { result, map_count };

  void init(Context const& ctx, GeometryPass const& geometry, uint32_t slots, VkSampler sampler, Method method);
  void record(VkCommandBuffer cb, uint32_t slot) const;
  void shutdown(Context const& ctx);
  Image const& image(uint32_t slot, Map map) const { return slots_.at(slot).maps.at(map); }

private:
  struct Slot {
    std::array<Image, map_count> maps;
  };
  std::vector<Slot> slots_;
  ComputePass copy_;
};

} // namespace gfx
