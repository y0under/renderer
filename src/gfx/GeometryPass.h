#pragma once

#include "gfx/GBuffer.h"
#include "gfx/Pipeline.h"
#include "gfx/SceneUniforms.h"

namespace gfx {

struct Meshes;

class GeometryPass {
public:
  void init(Context const& ctx, VkExtent2D extent, uint32_t slots);
  void shutdown(Context const& ctx);
  GBuffer const& targets(uint32_t slot) const { return targets_.at(slot); }

  // The caller has waited for the slot's last use, including display reads.
  void record(Context const& ctx, VkCommandBuffer cb, uint32_t slot, Meshes const& meshes,
              scene::Frame const& current, scene::Frame const* previous);

private:
  Pipeline pipeline_;
  SceneUniforms uniforms_;
  std::vector<GBuffer> targets_;
};

} // namespace gfx
