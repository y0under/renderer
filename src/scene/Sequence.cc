#include "scene/Sequence.h"

#include "math/Camera.h"

#include <cmath>
#include <stdexcept>

#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>

namespace scene {

namespace {

constexpr float floor_y = -1.35f;
constexpr glm::vec3 ivory{0.88f, 0.72f, 0.48f};
constexpr glm::vec3 teal{0.045f, 0.29f, 0.34f};
constexpr glm::vec3 clay{0.77f, 0.22f, 0.105f};

Object panel(uint32_t id, glm::vec3 center, float width, float height, Material material,
             float tilt = 0.0f) {
  auto m = glm::translate(glm::mat4(1), center);
  m = glm::rotate(m, tilt, {1, 0, 0});
  // The source quad spans 1.2 by 0.8 in local XY.
  material.noise_scale *= width / 1.2f;
  return {id, Shape::quad, glm::scale(m, {width / 1.2f, height / 0.8f, 1}), material};
}

Object model(ModelFit const& fit, uint32_t id, float x, float z, float size, float yaw, glm::vec3 color) {
  auto m = glm::translate(glm::mat4(1), {x, floor_y + fit.half_height * size, z});
  m = glm::rotate(m, yaw, {0, 1, 0});
  // Preserve the same lattice density in fitted local units for small and large OBJ files.
  Material material{color};
  material.noise_scale *= fit.transform[0][0];
  return {id, Shape::model, glm::scale(m, glm::vec3(size)) * fit.transform, material};
}

} // namespace

Frame Sequence::frame(uint64_t tick, float aspect, ModelFit const& fit, CameraOffset const& offset) const {
  uint32_t const k = tick % length;
  Frame f;
  f.scene = id;
  f.seed = seed;
  f.camera_cut = k == 0;
  f.light = {0.52f, 0.76f, 0.65f};

  glm::vec3 target(0);
  float distance = 7.0f;
  float yaw = 0.0f;
  float elevation = 0.16f;
  constexpr float turn = glm::two_pi<float>();
  switch (id) {
  case SceneId::S0:
  case SceneId::S5:
    yaw = 0.22f;
    elevation = 0.23f;
    if (id == SceneId::S5) {
      if (k >= light_frame) f.light = {-0.9f, 0.4f, -0.3f};
      if (k >= cut_frame) yaw = -0.72f;
      f.camera_cut |= k == cut_frame;
    }
    f.objects = {
      model(fit, 3, 0, 0, 1.22f, -0.28f, ivory),
      model(fit, 5, -2.45f, -0.65f, 0.72f, 0.62f, teal),
      model(fit, 6, 2.4f, 0.5f, 0.53f, -0.3f, clay),
    };
    break;
  case SceneId::S1:
    // One orbit followed by a lateral truck with fixed orientation.
    if (k < 300) yaw = 0.36f * std::sin(turn * k / 300.0f);
    else target.x = 0.66f * std::sin(turn * (k - 300) / 300.0f);
    f.objects = {
      panel(1, {-2.8f, 0.2f, 0}, 2.55f, 3.1f, {clay, Surface::uniform}),
      panel(2, {0, 0.2f, 0}, 2.55f, 3.1f, {teal, Surface::pattern}),
      model(fit, 3, 2.75f, 0, 1.1f, -0.34f, ivory),
    };
    break;
  case SceneId::S2: {
    uint32_t const t = k < length / 2 ? k : length - 1 - k;
    distance = 7.8f - 4.2f * t / 299.0f;
    f.objects = {
      panel(2, {-1.46f, 0, 0}, 2.7f, 2.7f, {teal, Surface::pattern}),
      model(fit, 3, 1.33f, 0, 1.08f, -0.24f, ivory),
    };
    break;
  }
  case SceneId::S3: {
    float x = 2.4f, angle = 0.0f;
    if (k < 200) x = -2.4f + 4.8f * k / 199.0f;
    else if (k < 400) angle = turn * (k - 200) / 199.0f;
    else x = -2.4f + 4.8f * std::abs(int(k) - 500) / 100.0f;
    f.objects.push_back(model(fit, 3, x, 0, 1.1f, angle, clay));
    break;
  }
  case SceneId::S4:
    elevation = 0;
    distance = 6;
    f.objects.push_back(panel(7, {0, 0, -1.4f}, 9.7f, 4.9f, {{1, 1, 1}, Surface::uniform}));
    if (board) {
      float const x = -5.3f + 10.6f * k / (length - 1);
      f.objects.push_back(panel(8, {x, 0, 0.7f}, 1.9f, 3.1f, {{1, 0, 0}, Surface::uniform}));
    }
    break;
  case SceneId::preview:
    throw std::invalid_argument("Preview has no fixed trajectory");
  }

  if (id != SceneId::S4) {
    f.objects.push_back(panel(4, {0, floor_y, 0}, 16, 11, {{0.20f, 0.26f, 0.31f}}, -turn / 4));
  }
  math::Camera camera;
  camera.set_perspective(glm::radians(45.0f), 0.1f, 100.0f);
  camera.set_orbit(target, distance / offset.zoom, yaw + offset.yaw, elevation + offset.elevation);
  f.vp = camera.view_projection(aspect);
  return f;
}

} // namespace scene
