#include "math/Camera.h"

#include <algorithm>
#include <cmath>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>

namespace math {

void Camera::set_perspective(float fovy_radians, float near_z, float far_z) {
  fovy_ = fovy_radians;
  near_z_ = near_z;
  far_z_ = far_z;
}

void Camera::set_look_at(glm::vec3 eye, glm::vec3 center, glm::vec3 up) {
  eye_ = eye;
  center_ = center;
  up_ = up;
}

void Camera::set_orbit(glm::vec3 center, float radius, float yaw, float elevation) {
  elevation = std::clamp(elevation, -1.5f, 1.5f);
  float const horizontal = radius * std::cos(elevation);
  set_look_at(center + glm::vec3(horizontal * std::sin(yaw), radius * std::sin(elevation),
                                 horizontal * std::cos(yaw)), center, {0, 1, 0});
}

glm::mat4 Camera::view_projection(float aspect) const {
  glm::mat4 const view = glm::lookAtRH(eye_, center_, up_);
  glm::mat4 proj = glm::perspectiveRH_ZO(fovy_, aspect, near_z_, far_z_);

  // The renderer uses a positive-height Vulkan viewport.
  proj[1][1] *= -1.0f;

  return proj * view;
}

glm::mat4 Camera::mvp(float aspect, glm::mat4 const& model) const {
  return view_projection(aspect) * model;
}

} // namespace math
