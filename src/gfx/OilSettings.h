#pragma once

#include <glm/glm.hpp>

namespace gfx {

// Inputs in linear color and output-pixel units. XY light coordinates are
// screen right and down, +Z points toward the viewer.
struct OilSettings {
  glm::vec4 brush{3.0f, 1.0f, 8.0f, 0.5f}; // base, min, max at 1080p, kappa
  glm::vec4 thresholds{1e-6f, 1e-7f, 1e-7f, 4.0f}; // energy, anisotropy, epsilon, aspect
  glm::vec4 light{-0.46f, -0.56f, 0.78f, 4.0f}; // light direction and relief gain
  glm::vec4 shading{0.34f, 0.88f, 0.24f, 28.0f}; // ambient, diffuse, specular, exponent
};

} // namespace gfx
