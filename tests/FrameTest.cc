#include "gfx/SceneUniforms.h"
#include "scene/Frame.h"

#include <stdexcept>
#include <utility>

namespace {
void require(bool condition, char const* what) {
  if (!condition) throw std::runtime_error(what);
}
} // namespace

int main() {
  using namespace scene;
  History history;
  Frame frame;
  frame.objects = {{42, Shape::model}, {7, Shape::quad}};
  frame.objects[0].model[3].y = 3.0f;
  frame.validate();
  require(!history.previous(frame) && history.submitted_count() == 0, "first frame");
  auto const initial = gfx::SceneData::pack(frame, nullptr);
  require(initial.objects[0].info.z == 0 && initial.objects[1].info.z == 0, "no initial motion");
  history.commit(Frame(frame));
  std::swap(frame.objects[0], frame.objects[1]);
  frame.objects[0].model[3].x = 2.0f;
  frame.vp[3].y = 1.0f;
  frame.objects.push_back({33, Shape::quad});
  // Preparing a frame, even twice, does not commit it if acquire is skipped.
  auto const* prev = history.previous(frame);
  require(prev && prev == history.previous(frame) && history.submitted_count() == 1, "skipped frame");
  require(prev->find(7)->model[3].x == 0 && prev->vp[3].y == 0 && !prev->find(33), "old transforms");
  auto const data = gfx::SceneData::pack(frame, prev);
  require(data.previous_vp == prev->vp && data.vp == frame.vp &&
          data.objects[0].previous_model == prev->find(7)->model &&
          data.objects[1].previous_model == prev->find(42)->model, "UBO follows IDs after reorder");
  require(data.objects[0].info.z == 1 && data.objects[1].info.z == 1 && data.objects[2].info.z == 0,
          "only the new object is invalid");
  frame.objects[1].teleported = true;
  auto const jump = gfx::SceneData::pack(frame, prev);
  require(jump.objects[0].info.z == 1 && jump.objects[1].info.z == 0, "per-object teleport");
  frame.objects[1].teleported = false;
  history.commit(Frame(frame));
  require(history.previous(frame)->find(7)->model[3].x == 2, "submitted transform");
  frame.camera_cut = true;
  require(!history.previous(frame), "camera cut");
  history.commit(Frame(frame));
  frame.camera_cut = false;
  require(history.previous(frame), "frame after cut");
  frame.seed++;
  require(!history.previous(frame), "seed change");
  frame.seed--;
  frame.scene = SceneId::S1;
  require(!history.previous(frame), "scene change");
  frame.scene = SceneId::preview;
  history.invalidate();
  require(!history.previous(frame) && history.submitted_count() == 3, "resize after submit");
  for (auto id : {0u, 42u}) {
    frame.objects.back().id = id;
    try {
      frame.validate();
      return 1;
    } catch (std::invalid_argument const&) {}
  }
}
