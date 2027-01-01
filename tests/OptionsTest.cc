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
  auto const s4 = parse({"--no-board", "--scene", "S4", "--view", "motion", "--frames", "7",
                         "--start-frame", "599", "--seed", "0", "--", "-model.obj"});
  auto const s5 = parse({"--scene", "S5", "--light-frame", "5", "--cut-frame", "12"});
  if (!s4 || s4->sequence.id != scene::SceneId::S4 || s4->sequence.board || s4->frames != 7 ||
      s4->start_frame != 599 || s4->sequence.seed != 0 || s4->view != gfx::View::motion ||
      !s5 || s5->sequence.light_frame != 5 || s5->sequence.cut_frame != 12 ||
      parse({"--scene", "S6"}) || parse({"--view", "id"}) || parse({"--scene", "S1", "--view", "uv"}) ||
      parse({"--scene", "S2", "--no-board"}) || parse({"--scene", "S5", "--cut-frame", "180"}) ||
      parse({"--scene", "S4", "--cut-frame", "500"}) || parse({"--scene", "S1", "--start-frame", "600"}) ||
      parse({"--frames", "0"}) || parse({"--frames", "-1"}) || parse({"--frames", "10x"}) ||
      parse({"--scene", "S3", "--seed", "4294967296"}) || parse({"--scene", "S3", "--scene", "S0"})) {
    std::fprintf(stderr, "Wrong replay options\n");
    return 1;
  }
  auto const b0 = parse({"--scene", "S1", "--method", "B0", "--brush-width", "5.5", "--gloss", "0"});
  auto const debug = parse({"--scene", "S3", "--view", "noise"});
  if (!b0 || b0->view != gfx::View::oil || b0->paint.brush.x != 5.5f || b0->paint.shading.z != 0 ||
      !debug || debug->method != gfx::Method::oil || parse({"--method", "B0"}) ||
      parse({"--scene", "S1", "--method", "B2"}) || parse({"--scene", "S1", "--brush-width", "0"}) ||
      parse({"--scene", "S4", "--view", "copy", "--method", "B0"}) ||
      parse({"--scene", "S1", "--relief", "nan"}) || parse({"--scene", "S1", "--gloss", "1.1"})) {
    std::fprintf(stderr, "Wrong paint options\n");
    return 1;
  }
  auto const run = parse({"--scene", "S5", "--method", "B0", "--output", "run"});
  if (!run || run->frames != scene::Sequence::length || run->output != "run" ||
      parse({"--output", "run"}) || parse({"--scene", "S1", "--output", "run"}) ||
      parse({"--scene", "S3", "--view", "noise", "--mode", "performance", "--output", "run"})) {
    return 1;
  }
  auto const wrap = parse({"--scene", "S1", "--view", "oil", "--output", "r", "--capture", "599,0",
                           "--start-frame", "599", "--frames", "2"});
  if (!wrap || wrap->capture != std::vector<uint32_t>{599, 0} ||
      parse({"--scene", "S1", "--method", "B0", "--capture", "0"}) ||
      parse({"--scene", "S1", "--view", "oil", "--output", "r", "--capture", "0,"}) ||
      parse({"--scene", "S1", "--view", "oil", "--output", "r", "--capture", "0,0"}) ||
      parse({"--scene", "S1", "--view", "oil", "--output", "r", "--capture", "600"}) ||
      parse({"--scene", "S1", "--view", "oil", "--output", "r", "--capture", "3", "--frames", "3"}) ||
      parse({"--scene", "S1", "--view", "oil", "--output", "r", "--capture", "0", "--mode", "performance"})) {
    return 1;
  }
  auto const size = parse({"--resolution", "1280x720"});
  if (!size || size->width != 1280 || size->height != 720 || parse({"--resolution", "-1x5"}) ||
      parse({"--resolution", "0x0"}) || parse({"--resolution", "1080"}) ||
      parse({"--resolution", "800x600x1"})) return 1;
  return 0;
}
