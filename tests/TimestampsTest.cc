#include "gfx/Timestamps.h"

#include <cmath>
#include <stdexcept>

int main() {
  using namespace gfx;
  auto check = [](bool ok) {
    if (!ok) throw std::runtime_error("Timestamp conversion or availability");
  };
  QuerySample const a{230, 1}, b{280, 1};
  check(elapsed(a, b, 0, 1, 0).reason == "timestamp_unsupported");
  check(elapsed(a, {280, 0}, 32, 1, 1).reason == "not_ready");
  check(elapsed({230, 0}, b, 32, 1, 1).reason == "not_ready");
  check(elapsed(a, a, 64, 1, 1).reason == "below_resolution");
  check(elapsed(a, b, 8, 1, 1).reason == "wrap_ambiguous");
  auto small = elapsed(a, {0x1218, 1}, 8, 2, 0.0002);
  check(small.available() && std::abs(small.ms - 0.0001) < 1e-12);
  auto full = elapsed({UINT64_MAX - 2, 1}, {3, 1}, 64, 1000, 1);
  check(full.available() && std::abs(full.ms - 0.006) < 1e-12);
  auto normal = elapsed({200, 1}, {1000200, 1}, 36, 1.5, 3);
  check(normal.available() && normal.ms == 1.5);
}
