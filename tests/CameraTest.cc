#include "math/Camera.h"

#include <cmath>
#include <cstdio>

int main() {
  math::Camera camera;
  camera.set_look_at({0, 0, 0}, {0, 0, -1}, {0, 1, 0});
  camera.set_perspective(glm::radians(90.0f), 0.25f, 64.0f);
  auto const mvp = camera.mvp(2.0f, glm::mat4(1.0f));

  auto project = [&](glm::vec3 p) {
    glm::vec4 const clip = mvp * glm::vec4(p, 1.0f);
    return glm::vec3(clip) / clip.w;
  };

  float const near_z = project({0, 0, -0.25f}).z;
  float const far_z = project({0, 0, -64}).z;
  if (!(std::abs(near_z) < 1e-5f && std::abs(far_z - 1.0f) < 1e-5f)) {
    std::fprintf(stderr, "Expected Vulkan NDC depths 0 and 1, got %g and %g\n", near_z, far_z);
    return 1;
  }

  // A positive-height Vulkan viewport puts the top edge at NDC y = -1.
  auto const top_right = project({2, 1, -1});
  if (!(std::abs(top_right.x - 1.0f) < 1e-5f && std::abs(top_right.y + 1.0f) < 1e-5f)) {
    std::fprintf(stderr, "Incorrect aspect ratio or Y orientation\n");
    return 1;
  }
  return 0;
}
