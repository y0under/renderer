#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace gfx {

enum class Method { geometry, copy, oil };
// Values sent to display.frag. The first six views are available in every scene.
enum class View : uint32_t { color, normal, motion, id, depth, validity, copy, gradient, tensor, count };
inline constexpr std::array<std::string_view, static_cast<size_t>(View::count)> view_names{
    "color", "normal", "motion", "id", "depth", "validity", "copy", "gradient", "tensor"};

} // namespace gfx
