#include "assets/ObjLoader.h"

#include <cmath>
#include <cstdio>

#include <glm/glm.hpp>

int main(int argc, char** argv) {
  if (argc != 2) {
    return 1;
  }
  auto const mesh = assets::ObjLoader::load(argv[1]);
  auto normal = [&](std::size_t corner) {
    auto const& n = mesh.vertices.at(mesh.indices.at(corner)).normal;
    return glm::vec3(n[0], n[1], n[2]);
  };

  glm::vec3 const expected = glm::normalize(glm::vec3(0, 2, 1));
  if (mesh.indices.size() != 9 || mesh.indices[0] == mesh.indices[3] ||
      !(glm::distance(normal(0), expected) < 1e-5f) ||
      !(glm::distance(normal(3), expected) < 1e-5f) ||
      !(glm::distance(normal(1), expected) < 1e-5f)) {
    std::fprintf(stderr, "Expected area-weighted normals shared across the UV seam\n");
    return 1;
  }
  if (normal(4) != glm::vec3(-1, 0, 0) || normal(2) != glm::vec3(0, 0, 1)) {
    std::fprintf(stderr, "Incorrect authored normal or face orientation\n");
    return 1;
  }
  if (!(std::abs(glm::length(normal(6)) - 1.0f) < 1e-5f)) {
    std::fprintf(stderr, "Degenerate geometry needs a finite unit normal\n");
    return 1;
  }
  return 0;
}
