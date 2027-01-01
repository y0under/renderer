#include "scene/Frame.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace scene {

void Frame::validate() const {
  for (auto const& object : objects) {
    if (object.id == 0 || find(object.id) != &object) {
      throw std::invalid_argument("Object IDs must be unique and nonzero");
    }
  }
}

Object const* Frame::find(std::uint32_t id) const {
  auto it = std::ranges::find(objects, id, &Object::id);
  return it != objects.end() ? &*it : nullptr;
}

Frame const* History::previous(Frame const& current) const {
  if (!last_ || current.camera_cut || last_->scene != current.scene || last_->seed != current.seed) {
    return nullptr;
  }
  return &*last_;
}

void History::commit(Frame&& submitted) {
  last_ = std::move(submitted);
  ++count_;
}

} // namespace scene
