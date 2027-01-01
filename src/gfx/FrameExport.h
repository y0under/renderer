#pragma once

#include "gfx/RunRecorder.h"

#include <array>

namespace gfx::capture {

// The first four planes feed streaming statistics. Only selected frames
// transfer the rest. Keep the names and bindings in the same order.
inline constexpr size_t statistics_planes = 4;
inline constexpr std::array names{"id", "attributes", "input", "b0", "normal", "motion",
                                  "depth", "gradient", "tensor", "noise", "height", "lighting"};
std::array<Image const*, names.size()> images(GeometryPass const& geometry, OilPass const& oil, uint32_t slot);

void manifest(Context const& ctx, RunConfig const& config, std::string const& id, VkExtent2D extent,
              uint32_t valid_bits, double period_ns);
void export_frame(std::filesystem::path const& directory, std::ostream& stats, std::string const& run,
                  uint64_t submission, uint32_t frame, scene::Frame const& state, Readback const& readback,
                  std::span<std::byte const> pixels, bool save);

} // namespace gfx::capture
