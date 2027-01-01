#pragma once

#include "gfx/Buffer.h"
#include "gfx/DescriptorSets.h"
#include "scene/Frame.h"

#include <array>
#include <vector>

namespace gfx {

// std140 layout shared with the geometry vertex shader.
struct alignas(16) ObjectData {
  glm::mat4 model;
  glm::mat4 previous_model;
  glm::vec4 color_noise;
  glm::uvec4 info; // ID, surface, previous transform valid, seed
};

struct alignas(16) SceneData {
  glm::mat4 vp;
  glm::mat4 previous_vp;
  glm::vec4 light;
  std::array<ObjectData, 16> objects;

  static SceneData pack(scene::Frame const& current, scene::Frame const* previous);
};
static_assert(sizeof(ObjectData) == 160 && offsetof(SceneData, objects) == 144);

class SceneUniforms {
public:
  void init(Context const& ctx, uint32_t slots);
  void shutdown(Context const& ctx);
  VkDescriptorSetLayout layout() const { return descriptors_.layout(); }
  VkDescriptorSet upload(Context const& ctx, uint32_t slot, scene::Frame const& current,
                         scene::Frame const* previous);

private:
  DescriptorSets descriptors_;
  std::vector<Buffer> buffers_;
};

} // namespace gfx
