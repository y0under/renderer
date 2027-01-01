#pragma once

#include "gfx/OilSettings.h"
#include "gfx/View.h"
#include "scene/Sequence.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <vector>

struct Options {
  char const* model_path = "assets/model.obj";
  bool performance = false;
  scene::Sequence sequence;
  gfx::View view = gfx::View::color;
  gfx::Method method = gfx::Method::geometry;
  gfx::OilSettings paint;
  std::string_view output;
  std::vector<uint32_t> capture;
  int width = 0, height = 0; // Preserve the default GLFW scaling when unspecified.
  uint32_t start_frame = 0;
  uint32_t frames = 0; // Interactive by default, one clip when recording.
};

inline std::optional<Options> parse_options(std::span<char const* const> args) {
  Options options;
  std::set<std::string_view> seen;
  bool has_model = false;
  bool positional = false;
  while (!args.empty()) {
    std::string_view const arg = args.front();
    args = args.subspan(1);
    if (!positional && arg == "--") {
      positional = true;
      continue;
    }
    if (positional || !arg.starts_with('-')) {
      if (has_model || arg.empty()) return std::nullopt;
      options.model_path = arg.data();
      has_model = true;
      continue;
    }
    if (!seen.insert(arg).second) return std::nullopt;
    if (arg == "--no-board") {
      options.sequence.board = false;
      continue;
    }
    if (args.empty()) return std::nullopt;
    std::string_view const value = args.front();
    args = args.subspan(1);
    if (arg == "--mode") {
      if (value != "quality" && value != "performance") return std::nullopt;
      options.performance = value == "performance";
    } else if (arg == "--resolution") {
      auto const separator = value.find('x');
      if (separator == value.npos) return std::nullopt;
      auto dimension = [](std::string_view s, int& n) {
        auto const end = s.data() + s.size();
        auto const [ptr, ec] = std::from_chars(s.data(), end, n);
        return ec == std::errc{} && ptr == end && n > 0;
      };
      if (!dimension(value.substr(0, separator), options.width) ||
          !dimension(value.substr(separator + 1), options.height)) return std::nullopt;
    } else if (arg == "--output") {
      if (value.empty() || value.starts_with("--")) return std::nullopt;
      options.output = value;
    } else if (arg == "--capture") {
      auto list = value;
      for (;;) {
        auto const comma = list.find(',');
        auto const field = list.substr(0, comma);
        uint32_t index{};
        auto const end = field.data() + field.size();
        auto const [ptr, ec] = std::from_chars(field.data(), end, index);
        if (ec != std::errc{} || ptr != end || index >= scene::Sequence::length ||
            std::ranges::find(options.capture, index) != options.capture.end()) return std::nullopt;
        options.capture.push_back(index);
        if (comma == list.npos) break;
        list.remove_prefix(comma + 1);
      }
    } else if (arg == "--method") {
      if (value != "B0") return std::nullopt;
      options.method = gfx::Method::oil;
    } else if (arg == "--brush-width" || arg == "--relief" || arg == "--gloss" || arg == "--paint-angle") {
      // argv supplies null-terminated strings. The macOS runtime may only export integer from_chars.
      if (value.empty() || value.find_first_not_of("0123456789+-.eE") != value.npos) return std::nullopt;
      char* end = nullptr;
      errno = 0;
      float const x = std::strtof(value.data(), &end);
      if (errno == ERANGE || end != value.data() + value.size() || !std::isfinite(x)) return std::nullopt;
      if (arg == "--brush-width" && x >= 1 && x <= 8) options.paint.brush.x = x;
      else if (arg == "--relief" && x >= 0 && x <= 32) options.paint.light.w = x;
      else if (arg == "--gloss" && x >= 0 && x <= 1) options.paint.shading.z = x;
      else if (arg == "--paint-angle" && std::abs(x) <= 360) {
        auto& l = options.paint.light;
        float const radius = std::hypot(l.x, l.y);
        l.x = radius * std::cos(glm::radians(x));
        l.y = radius * std::sin(glm::radians(x));
      } else return std::nullopt;
      options.method = gfx::Method::oil;
    } else if (arg == "--scene") {
      if (value.size() != 2 || value[0] != 'S' || value[1] < '0' || value[1] > '5') return std::nullopt;
      options.sequence.id = static_cast<scene::SceneId>(int(scene::SceneId::S0) + (value[1] - '0'));
    } else if (arg == "--view") {
      auto const it = std::ranges::find(gfx::view_names, value);
      if (it == gfx::view_names.end()) return std::nullopt;
      options.view = static_cast<gfx::View>(it - gfx::view_names.begin());
    } else {
      uint32_t number{};
      auto const end = value.data() + value.size();
      auto const [ptr, ec] = std::from_chars(value.data(), end, number);
      if (ec != std::errc{} || ptr != end) return std::nullopt;
      if (arg == "--seed") options.sequence.seed = number;
      else if (arg == "--light-frame") options.sequence.light_frame = number;
      else if (arg == "--cut-frame") options.sequence.cut_frame = number;
      else if (arg == "--start-frame") options.start_frame = number;
      else if (arg == "--frames" && number > 0) options.frames = number;
      else return std::nullopt;
    }
  }
  auto const& seq = options.sequence;
  if (options.view == gfx::View::copy) {
    if (options.method == gfx::Method::oil) return std::nullopt;
    options.method = gfx::Method::copy;
  }
  if (options.view > gfx::View::copy) options.method = gfx::Method::oil;
  if (options.method == gfx::Method::oil && !seen.contains("--view")) options.view = gfx::View::oil;
  if (!options.output.empty()) {
    if (options.method != gfx::Method::oil || (options.performance && options.view != gfx::View::oil)) {
      return std::nullopt;
    }
    if (!options.frames) options.frames = seq.length;
  }
  if (seq.id == scene::SceneId::preview &&
      (options.method != gfx::Method::geometry || seen.contains("--seed") ||
       seen.contains("--view") || seen.contains("--start-frame"))) return std::nullopt;
  if (!seq.board && seq.id != scene::SceneId::S4) return std::nullopt;
  if (seq.id != scene::SceneId::S5 && (seen.contains("--light-frame") || seen.contains("--cut-frame"))) {
    return std::nullopt;
  }
  if (options.start_frame >= seq.length || seq.light_frame >= seq.cut_frame || seq.cut_frame >= seq.length) {
    return std::nullopt;
  }
  for (auto frame : options.capture) {
    if (options.output.empty() || options.performance ||
        (frame + seq.length - options.start_frame) % seq.length >= options.frames) return std::nullopt;
  }
  return options;
}
