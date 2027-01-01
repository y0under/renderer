#include "assets/ObjLoader.h"

#include <cstdio>
#include <initializer_list>

#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>

int main(int argc, char** argv) {
  if (argc != 2) {
    return 1;
  }
  auto const mesh = assets::ObjLoader::load(argv[1]);
  if (mesh.indices.size() != 36) {
    std::fprintf(stderr, "Expected 12 triangles in the preview cube\n");
    return 1;
  }

  for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
    auto const& a = mesh.vertices.at(mesh.indices[i]);
    auto const& b = mesh.vertices.at(mesh.indices[i + 1]);
    auto const& c = mesh.vertices.at(mesh.indices[i + 2]);
    auto const p = glm::make_vec3(a.pos);
    auto const face = glm::cross(glm::make_vec3(b.pos) - p, glm::make_vec3(c.pos) - p);
    // The cube contains the origin. Each triangle must face away from it.
    if (!(glm::dot(face, p) > 0.0f)) {
      std::fprintf(stderr, "Cube triangle %zu is inward-facing or degenerate\n", i / 3);
      return 1;
    }
    auto const direction = glm::normalize(face);
    for (auto const* vertex : {&a, &b, &c}) {
      if (!(glm::distance(direction, glm::make_vec3(vertex->normal)) < 1e-5f)) {
        std::fprintf(stderr, "Cube triangle %zu disagrees with its OBJ normals\n", i / 3);
        return 1;
      }
    }
  }
  return 0;
}
