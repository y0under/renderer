#pragma once

#include "gfx/Timestamps.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>

namespace gfx {

class Context;
class GeometryPass;
class OilPass;

struct RunConfig {
  std::filesystem::path directory;
  uint32_t start_frame{};
};

using Clock = std::chrono::steady_clock;
inline double milliseconds(Clock::time_point from, Clock::time_point to) {
  return std::chrono::duration<double, std::milli>(to - from).count();
}

struct CpuTimes {
  Clock::time_point before_wait, ready, before_acquire, acquired, recorded, before_present, presented;
};

class RunRecorder {
public:
  void init(Context const& ctx, uint32_t slots, RunConfig const& config);
  void targets(GeometryPass const& geometry, OilPass const& oil, uint64_t submission);
  bool enabled() const { return !slots_.empty(); }
  Timestamps stamps(uint32_t slot) const { return {pool_, slot * Timestamps::count}; }

  void submitted(uint32_t slot, uint64_t submission, CpuTimes const& times);
  // The caller waits for the slot fence or for the device to become idle.
  void collect(Context const& ctx, uint32_t slot);
  void flush();
  void shutdown(Context const& ctx);

private:
  struct Pending {
    bool active{};
    uint64_t submission{};
    CpuTimes times;
  };
  RunConfig config_;
  std::string run_id_;
  std::vector<Pending> slots_;
  VkQueryPool pool_{};
  uint32_t valid_bits_{};
  double period_ns_{};
  VkExtent2D extent_{};
  uint64_t memory_bytes_{};
  std::ofstream timings_, memory_;
};

} // namespace gfx
