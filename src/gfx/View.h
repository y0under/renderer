#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace gfx {

// Values sent to display.frag and bound to keys 1 through 6.
enum class View : uint32_t { color, normal, motion, id, depth, validity };
inline constexpr std::array<std::string_view, 6> view_names{
    "color", "normal", "motion", "id", "depth", "validity"};

} // namespace gfx
