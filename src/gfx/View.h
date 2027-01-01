#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace gfx {

enum class Method { geometry, copy };
// Values sent to display.frag. The first six views are available in every scene.
enum class View : uint32_t { color, normal, motion, id, depth, validity, copy };
inline constexpr std::array<std::string_view, 7> view_names{
    "color", "normal", "motion", "id", "depth", "validity", "copy"};

} // namespace gfx
