#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include <glm/glm.hpp>

namespace scene {

enum class SceneId { preview, S0, S1, S2, S3, S4, S5 };
enum class Shape { model, quad };
enum class Surface : std::uint32_t { shaded, uniform, pattern, checker };

struct Material {
  glm::vec3 color{1.0f};
  Surface surface = Surface::shaded;
  float noise_scale = 64.0f;
  float fallback_angle = 0.0f; // radians in screen space
};

struct Object {
  std::uint32_t id; // Stable across draws, zero is reserved for empty pixels.
  Shape shape;
  glm::mat4 model{1.0f};
  Material material{};
  bool teleported = false;
};

struct Frame {
  SceneId scene = SceneId::preview;
  std::uint32_t seed = 0;
  glm::mat4 vp{1.0f};
  glm::vec3 light{0.4f, 0.8f, 0.5f};
  std::vector<Object> objects;
  bool camera_cut = false;

  void validate() const;
  Object const* find(std::uint32_t id) const;
};

// The old snapshot is consumed while recording, and replaced only on successful submit.
class History {
public:
  Frame const* previous(Frame const& current) const;
  void commit(Frame&& submitted);
  void invalidate() { last_.reset(); }
  std::uint64_t submitted_count() const { return count_; }

private:
  std::optional<Frame> last_;
  std::uint64_t count_ = 0;
};

} // namespace scene
