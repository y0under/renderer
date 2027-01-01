#include "Options.h"

#include <cstdio>
#include <initializer_list>
#include <string_view>

int main() {
  auto parse = [](std::initializer_list<char const*> args) { return parse_options(args); };
  auto const defaults = parse({});
  auto const model = parse({"my model.obj"});
  auto const explicit_mode = parse({"--mode", "quality"});
  auto const performance = parse({"--mode", "performance", "bunny.obj"});
  auto const escaped = parse({"--", "-model.obj"});
  if (!defaults || defaults->performance || std::string_view(defaults->model_path) != "assets/model.obj" ||
      !model || model->performance || std::string_view(model->model_path) != "my model.obj" ||
      !explicit_mode || explicit_mode->performance ||
      !performance || !performance->performance || std::string_view(performance->model_path) != "bunny.obj" ||
      !escaped || std::string_view(escaped->model_path) != "-model.obj") {
    std::fprintf(stderr, "Wrong mode or OBJ path\n");
    return 1;
  }
  if (parse({"--mode"}) || parse({"--mode", "fast"}) || parse({"--unknown"}) ||
      parse({"--mode", "quality", "--mode", "performance"}) || parse({"a.obj", "b.obj"})) {
    std::fprintf(stderr, "Accepted invalid command line\n");
    return 1;
  }
  return 0;
}
