#pragma once

#include <optional>
#include <span>
#include <string_view>

struct Options {
  char const* model_path = "assets/model.obj";
  bool performance = false;
};

inline std::optional<Options> parse_options(std::span<char const* const> args) {
  Options options;
  bool has_mode = false;
  bool has_model = false;
  bool positional = false;
  while (!args.empty()) {
    std::string_view const arg = args.front();
    if (!positional && arg == "--") {
      positional = true;
    } else if (!positional && arg == "--mode") {
      if (has_mode || args.size() < 2) {
        return std::nullopt;
      }
      args = args.subspan(1);
      std::string_view const mode = args.front();
      if (mode != "quality" && mode != "performance") {
        return std::nullopt;
      }
      options.performance = mode == "performance";
      has_mode = true;
    } else {
      if (has_model || arg.empty() || (!positional && arg.starts_with('-'))) {
        return std::nullopt;
      }
      options.model_path = args.front();
      has_model = true;
    }
    args = args.subspan(1);
  }
  return options;
}
