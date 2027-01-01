#pragma once

#include "gfx/View.h"
#include "scene/Sequence.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <set>
#include <span>
#include <string_view>

struct Options {
  char const* model_path = "assets/model.obj";
  bool performance = false;
  scene::Sequence sequence;
  gfx::View view = gfx::View::color;
  gfx::Method method = gfx::Method::geometry;
  uint32_t start_frame = 0;
  uint32_t frames = 0; // Unlimited unless --frames is supplied.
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
  if (options.view == gfx::View::copy) options.method = gfx::Method::copy;
  if (options.view > gfx::View::copy) options.method = gfx::Method::oil;
  if (seq.id == scene::SceneId::preview &&
      (seen.contains("--seed") || seen.contains("--view") || seen.contains("--start-frame"))) return std::nullopt;
  if (!seq.board && seq.id != scene::SceneId::S4) return std::nullopt;
  if (seq.id != scene::SceneId::S5 && (seen.contains("--light-frame") || seen.contains("--cut-frame"))) {
    return std::nullopt;
  }
  if (options.start_frame >= seq.length || seq.light_frame >= seq.cut_frame || seq.cut_frame >= seq.length) {
    return std::nullopt;
  }
  return options;
}
