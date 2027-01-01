#pragma once

#include "scene/Frame.h"

namespace scene {

struct ModelFit {
  glm::mat4 transform{1.0f};
  float half_height = 1.0f;
};

struct CameraOffset {
  float yaw = 0;
  float elevation = 0;
  float zoom = 1;
};

struct Sequence {
  static constexpr uint32_t length = 600;
  static constexpr float step_seconds = 1.0f / 60.0f;

  SceneId id = SceneId::preview;
  uint32_t seed = 173;
  bool board = true;
  uint32_t light_frame = 180;
  uint32_t cut_frame = 420;

  // Tick is the start offset plus the number of successful submissions.
  Frame frame(uint64_t tick, float aspect, ModelFit const& fit = {},
              CameraOffset const& offset = {}) const;
};

} // namespace scene
