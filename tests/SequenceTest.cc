#include "scene/Sequence.h"

#include <stdexcept>

namespace {

using namespace scene;
constexpr float aspect = 16.f / 9.f;

void require(bool ok, char const* what) {
  if (!ok) throw std::runtime_error(what);
}

void same_scene(Frame const& a, Frame const& b) {
  require(a.scene == b.scene && a.vp == b.vp && a.seed == b.seed && a.light == b.light &&
          a.objects.size() == b.objects.size(), "Replay changed frame state");
  for (auto const& obj : a.objects) {
    auto const* other = b.find(obj.id);
    require(other && obj.model == other->model && obj.shape == other->shape &&
            obj.material.color == other->material.color && obj.material.surface == other->material.surface &&
            obj.material.noise_scale == other->material.noise_scale, "Replay changed object");
  }
}

} // namespace

int main() {
  for (auto const id : {SceneId::S0, SceneId::S1, SceneId::S2, SceneId::S3, SceneId::S4, SceneId::S5}) {
    Sequence const seq{id, 1771};
    for (uint32_t i = 0; i < Sequence::length; ++i) {
      auto const a = seq.frame(i, aspect);
      a.validate();
      auto const b = seq.frame(Sequence::length + i, aspect);
      same_scene(a, b);
      require(a.seed == 1771 && a.camera_cut == b.camera_cut &&
              a.camera_cut == (i == 0 || (id == SceneId::S5 && i == 420)), "Reset event or seed");
      if (id == SceneId::S0) same_scene(a, seq.frame(0, aspect));
      if (id == SceneId::S2) same_scene(a, seq.frame(599 - i, aspect));
    }
  }

  Sequence const s1{SceneId::S1};
  auto const start = s1.frame(0, aspect);
  auto const orbit = s1.frame(75, aspect);
  auto const truck = s1.frame(375, aspect);
  require(start.find(1)->material.surface == Surface::uniform &&
          start.find(2)->material.surface == Surface::pattern &&
          start.find(3)->material.surface == Surface::shaded, "Three simultaneous S1 regions");
  require(orbit.vp[0] != start.vp[0] && truck.vp[0] == start.vp[0] && truck.vp[3] != start.vp[3],
          "Separate S1 camera motions");
  require(start.vp != s1.frame(0, aspect, {}, {.yaw = 0.1f, .zoom = 1.1f}).vp, "Manual camera");

  Sequence const s3{SceneId::S3};
  auto matrix = [&](int frame) { return s3.frame(frame, aspect).find(3)->model; };
  require(s3.frame(0, aspect).vp == s3.frame(500, aspect).vp &&
          matrix(0)[3].x < matrix(199)[3].x && matrix(200)[3] == matrix(250)[3] &&
          matrix(200)[0] != matrix(250)[0] && matrix(499)[3].x > matrix(500)[3].x &&
          matrix(501)[3].x > matrix(500)[3].x, "S3 translation, rotation, reversal");

  Sequence s4{SceneId::S4};
  auto const board = s4.frame(300, aspect);
  require(board.find(8) && s4.frame(100, aspect).find(8)->model != board.find(8)->model, "Moving board");
  s4.board = false;
  auto const wall = s4.frame(300, aspect);
  require(!wall.find(8) && board.vp == wall.vp && board.find(7)->model == wall.find(7)->model,
          "Paired wall-only frame");

  Sequence const s5{.id = SceneId::S5, .light_frame = 41, .cut_frame = 95};
  require(s5.frame(40, aspect).light != s5.frame(41, aspect).light &&
          s5.frame(40, aspect).vp == s5.frame(94, aspect).vp &&
          s5.frame(94, aspect).vp != s5.frame(95, aspect).vp &&
          s5.frame(95, aspect).camera_cut && !s5.frame(96, aspect).camera_cut, "S5 event frames");
}
