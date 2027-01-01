#include "gfx/FrameExport.h"

#include "gfx/Context.h"
#include "gfx/OilPass.h"

#include <bit>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>

#include <glm/gtc/type_ptr.hpp>

namespace gfx::capture {

std::array<Image const*, names.size()> images(GeometryPass const& geometry, OilPass const& oil, uint32_t slot) {
  auto const& g = geometry.targets(slot);
  return {&g.image(GBuffer::id), &oil.image(slot, OilPass::attributes),
          &g.image(GBuffer::color), &oil.image(slot, OilPass::result),
          &g.image(GBuffer::normal), &g.image(GBuffer::motion), &g.image(GBuffer::depth),
          &oil.image(slot, OilPass::gradient), &oil.image(slot, OilPass::tensor),
          &oil.image(slot, OilPass::noise), &oil.image(slot, OilPass::height), &oil.image(slot, OilPass::lighting)};
}

namespace {

std::ofstream output(std::filesystem::path const& path) {
  std::ofstream file;
  file.exceptions(std::ios::failbit | std::ios::badbit);
  file.open(path, std::ios::binary);
  file << std::boolalpha << std::setprecision(std::numeric_limits<float>::max_digits10);
  return file;
}

std::string quote(std::string_view value) {
  std::ostringstream out;
  out << '"' << std::hex << std::setfill('0');
  for (unsigned char c : value) {
    if (c < 32) out << "\\u" << std::setw(4) << unsigned(c);
    else {
      if (c == '"' || c == '\\') out << '\\';
      out << c;
    }
  }
  out << '"';
  return out.str();
}

template<typename T>
std::string array_json(T const& v) {
  std::ostringstream out;
  out << '[' << std::setprecision(std::numeric_limits<float>::max_digits10);
  bool first = true;
  for (auto x : v) {
    if (!first) out << ',';
    first = false;
    out << x;
  }
  out << ']';
  return out.str();
}

template<typename T>
std::string floats(T const& v) {
  return array_json(std::span(glm::value_ptr(v), sizeof(v) / sizeof(float)));
}

char const* region(scene::Frame const& state, scene::Object const& object) {
  // S1's floor shares the lighting model with the OBJ, but is outside ID 3.
  if (state.scene == scene::SceneId::S1 && object.id == 4) return "floor";
  if (state.scene == scene::SceneId::S4) return object.id == 7 ? "wall" : "board";
  switch (object.material.surface) {
  case scene::Surface::uniform: return "uniform";
  case scene::Surface::pattern: return "pattern";
  case scene::Surface::shaded: return "shaded";
  case scene::Surface::checker: return "checker";
  }
  throw std::logic_error("Unknown material");
}

// NumPy v1.0, row-major [height, width, channels], top-left pixel first.
// Preserve exact GPU channel types. Scalar images omit the channel axis.
void write_array(std::filesystem::path const& path, PixelPlane const& plane) {
  auto const format = image_format(plane.format);
  std::ostringstream description;
  description << "{'descr': '" << format.dtype << "', 'fortran_order': False, 'shape': ("
              << plane.extent.height << ", " << plane.extent.width;
  if (format.channels > 1) description << ", " << format.channels;
  description << "), }";
  auto header = description.str();
  header.append((64 - (11 + header.size()) % 64) % 64, ' ');
  header += '\n';
  auto out = output(path);
  out.write("\x93NUMPY\x01\x00", 8);
  out.put(static_cast<char>(header.size() & 255));
  out.put(static_cast<char>(header.size() >> 8));
  out << header;
  if constexpr (std::endian::native == std::endian::little) {
    out.write(reinterpret_cast<char const*>(plane.bytes.data()), plane.bytes.size());
  } else {
    auto const bytes = format.bytes / format.channels;
    for (size_t i = 0; i < plane.bytes.size(); i += bytes) {
      for (unsigned j = bytes; j > 0; --j) out.put(char(plane.bytes[i + j - 1]));
    }
  }
  out.close();
}

struct RegionStats {
  uint64_t count{}, undefined{};
  double width{}, color_change{};
};

void statistics(std::ostream& out, std::string const& run, uint64_t submission, uint32_t frame,
                scene::Frame const& state, std::array<PixelPlane, statistics_planes> const& planes) {
  auto const& [ids, attributes, input, oil] = planes;
  std::vector<RegionStats> stats(state.objects.size());
  size_t index = 0;
  for (size_t i = 0; i < size_t(ids.extent.width) * ids.extent.height; ++i) {
    auto const id = ids.read<uint32_t>(i);
    if (!id) continue;
    if (state.objects.at(index).id != id) {
      auto const* object = state.find(id);
      if (!object) throw std::runtime_error("Readback ID missing from submitted frame");
      index = object - state.objects.data();
    }
    auto& s = stats[index];
    auto const a = attributes.rgba(i);
    auto const delta = glm::abs(oil.rgba(i) - input.rgba(i));
    if (!std::isfinite(a.x + a.y + a.z + a.w + delta.x + delta.y + delta.z)) {
      throw std::runtime_error("Nonfinite paint attributes or color");
    }
    ++s.count;
    s.undefined += a.w == 0;
    s.width += std::exp(a.z);
    s.color_change += (delta.x + delta.y + delta.z) / 3.0;
  }
  for (size_t i = 0; i < stats.size(); ++i) {
    auto const& object = state.objects[i];
    auto const& s = stats[i];
    out << run << ',' << submission << ',' << frame << ',' << region(state, object) << ','
        << object.id << ',' << s.count << ',';
    if (s.count) {
      out << double(s.undefined) / s.count << ',' << s.width / s.count << ',' << s.color_change / s.count;
    } else {
      out << ",,"; // An empty region has no measured mean.
    }
    out << '\n';
  }
}

} // namespace

void manifest(Context const& ctx, RunConfig const& c, std::string const& id, VkExtent2D extent,
              uint32_t valid_bits, double period_ns) {
  VkPhysicalDeviceProperties props{};
  vkGetPhysicalDeviceProperties(ctx.physical_device(), &props);
  auto const& seq = c.sequence;
  auto file = output(c.directory / "manifest.json");
  file << "{\n  \"version\": 1, \"run_id\": " << quote(id) << ", \"method\": \"B0\",\n"
       << "  \"commit\": " << quote(RENDERER_REVISION) << ", \"build\": " << quote(RENDERER_BUILD)
       << ", \"os\": " << quote(RENDERER_PLATFORM) << ", \"sdk\": " << quote(RENDERER_SDK) << ",\n"
       << "  \"gpu\": " << quote(props.deviceName) << ", \"driver_version\": " << props.driverVersion
       << ", \"queue_family\": " << ctx.graphics_queue_family() << ",\n"
       << "  \"mode\": " << quote(c.performance ? "performance" : "quality")
       << ", \"validation\": " << !c.performance << ", \"view\": " << quote(view_names[size_t(c.view)]) << ",\n"
       << "  \"scene\": \"S" << int(seq.id) - int(scene::SceneId::S0) << "\", \"seed\": " << seq.seed
       << ", \"board\": " << seq.board << ", \"light_frame\": " << seq.light_frame
       << ", \"cut_frame\": " << seq.cut_frame << ",\n"
       << "  \"model\": " << quote(c.model.string()) << ", \"model_bytes\": " << std::filesystem::file_size(c.model)
       << ", \"start_frame\": " << c.start_frame << ", \"requested_frames\": " << c.frames << ",\n"
       << "  \"initial_width\": " << extent.width << ", \"initial_height\": " << extent.height << ",\n"
       << "  \"clip_length\": " << seq.length << ", \"step_seconds\": " << seq.step_seconds
       << ", \"fov_y_degrees\": 45, \"exposure\": 1, \"noise\": \"N0\",\n"
       << "  \"s1_ids\": {\"uniform\": 1, \"pattern\": 2, \"shaded\": 3},\n"
       << "  \"brush_1080\": " << floats(c.paint.brush) << ", \"thresholds_aspect\": " << floats(c.paint.thresholds)
       << ", \"light_relief\": " << floats(c.paint.light) << ", \"shading\": " << floats(c.paint.shading) << ",\n"
       << "  \"timestamp_valid_bits\": " << valid_bits << ", \"timestamp_period_ns\": " << period_ns
       << ", \"stages\": [\"TOP_OF_PIPE\", \"BOTTOM_OF_PIPE\"],\n"
       << "  \"capture_frames\": " << array_json(c.capture)
       << ", \"resolution_per_submission\": \"timings.csv\", \"allocation_table\": \"memory.csv\"\n}\n";
  file.close();
}

void export_frame(std::filesystem::path const& directory, std::ostream& stats, std::string const& run,
                  uint64_t submission, uint32_t frame, scene::Frame const& state, Readback const& readback,
                  std::span<std::byte const> pixels, bool save) {
  std::array<PixelPlane, statistics_planes> inputs{};
  for (size_t i = 0; i < inputs.size(); ++i) inputs[i] = readback.plane(pixels, i);
  statistics(stats, run, submission, frame, state, inputs);
  if (!save) return;

  auto const path = directory / "captures" / (std::to_string(submission) + "-f" + std::to_string(frame));
  std::filesystem::create_directories(path);
  auto info = output(path / "state.json");
  info << "{\n  \"run_id\": " << quote(run) << ", \"submission\": " << submission << ", \"frame\": " << frame
       << ", \"camera_cut\": " << state.camera_cut << ", \"width\": " << inputs[0].extent.width
       << ", \"height\": " << inputs[0].extent.height << ",\n  \"vp\": " << floats(state.vp)
       << ", \"scene_light\": " << floats(state.light) << ",\n  \"objects\": [";
  for (size_t i = 0; i < state.objects.size(); ++i) {
    auto const& obj = state.objects[i];
    auto const& m = obj.material;
    if (i) info << ',';
    info << "\n    {\"id\": " << obj.id << ", \"shape\": " << quote(obj.shape == scene::Shape::model ? "obj" : "quad")
         << ", \"region\": " << quote(region(state, obj)) << ", \"color\": " << floats(m.color)
         << ", \"noise_scale\": " << m.noise_scale << ", \"fallback_angle\": " << m.fallback_angle
         << ", \"model\": " << floats(obj.model) << '}';
  }
  info << "\n  ],\n  \"images\": {";
  for (size_t i = 0; i < names.size(); ++i) {
    auto const plane = readback.plane(pixels, i);
    auto const filename = std::string(names[i]) + ".npy";
    write_array(path / filename, plane);
    if (i) info << ',';
    info << "\n    " << quote(filename) << ": " << quote(image_format(plane.format).name);
  }
  info << "\n  }\n}\n";
  info.close();
}

} // namespace gfx::capture
