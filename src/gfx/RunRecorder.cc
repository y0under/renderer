#include "gfx/RunRecorder.h"

#include "gfx/Check.h"
#include "gfx/Context.h"
#include "gfx/OilPass.h"
#include "gfx/FrameExport.h"
#include "scene/Sequence.h"

#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <stdexcept>

namespace gfx {

namespace {

void open_file(std::ofstream& stream, std::filesystem::path const& path) {
  stream.exceptions(std::ios::failbit | std::ios::badbit);
  stream.open(path);
  stream << std::setprecision(10);
}

} // namespace

void RunRecorder::init(Context const& ctx, uint32_t slots, VkExtent2D extent, RunConfig const& config) {
  if (config.directory.empty()) return;
  config_ = config;
  std::filesystem::create_directories(config.directory);
  if (!std::filesystem::is_empty(config.directory)) {
    throw std::runtime_error("Output directory must be empty: " + config.directory.string());
  }
  run_id_ = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
  slots_.resize(slots);
  open_file(timings_, config.directory / "timings.csv");
  open_file(memory_, config.directory / "memory.csv");
  timings_ << "run_id,submission,frame,slot,width,height,pass,gpu_ms,cpu_ms,available,reason,memory_bytes\n";
  memory_ << "run_id,first_submission,slot,image,width,height,format,logical_bytes,allocated_bytes\n";

  if (!config.performance) {
    open_file(frames_, config.directory / "frames.csv");
    frames_ << "run_id,submission,frame,region,object_id,valid_pixels,undefined_axis_fraction,"
               "mean_width_px,mean_abs_rgb_change\n";
  }
  uint32_t n{};
  vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical_device(), &n, nullptr);
  std::vector<VkQueueFamilyProperties> queues(n);
  vkGetPhysicalDeviceQueueFamilyProperties(ctx.physical_device(), &n, queues.data());
  VkPhysicalDeviceProperties props{};
  vkGetPhysicalDeviceProperties(ctx.physical_device(), &props);
  valid_bits_ = queues.at(ctx.graphics_queue_family()).timestampValidBits;
  period_ns_ = props.limits.timestampPeriod;
  std::fprintf(stderr, "[oil] timestampValidBits=%u timestampPeriod=%g ns, TOP_OF_PIPE to BOTTOM_OF_PIPE\n",
               valid_bits_, period_ns_);
  capture::manifest(ctx, config, run_id_, extent, valid_bits_, period_ns_);
  if (valid_bits_ && period_ns_ > 0) {
    VkQueryPoolCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    info.queryType = VK_QUERY_TYPE_TIMESTAMP;
    info.queryCount = slots * Timestamps::count;
    check_result(vkCreateQueryPool(ctx.device(), &info, nullptr, &pool_), "vkCreateQueryPool");
  }
}

void RunRecorder::targets(GeometryPass const& geometry, OilPass const& oil, uint64_t submission) {
  if (!enabled()) return;
  memory_bytes_ = 0;
  extent_ = geometry.targets(0).extent();
  for (uint32_t slot = 0; slot < slots_.size(); ++slot) {
    auto log = [&](char const* label, Image const& image) {
      auto const format = image_format(image.format());
      uint64_t const bytes = uint64_t(extent_.width) * extent_.height * format.bytes;
      memory_ << run_id_ << ',' << submission << ',' << slot << ',' << label << ',' << extent_.width
              << ',' << extent_.height << ',' << format.name << ',' << bytes << ',' << image.allocation_size() << '\n';
      memory_bytes_ += image.allocation_size();
    };
    auto const images = capture::images(geometry, oil, slot);
    for (size_t i = 0; i < images.size(); ++i) log(capture::names[i], *images[i]);
  }
  memory_.flush();
}

void RunRecorder::record(Context const& ctx, VkCommandBuffer cb, uint32_t slot, uint64_t submission,
                         scene::Frame const& frame, GeometryPass const& geometry, OilPass const& oil) {
  if (config_.performance) return;
  uint32_t const index = (config_.start_frame + submission) % scene::Sequence::length;
  auto& pending = slots_.at(slot);
  pending.frame = frame;
  pending.capture = std::ranges::find(config_.capture, index) != config_.capture.end();
  auto const images = capture::images(geometry, oil, slot);
  auto const count = pending.capture ? images.size() : capture::statistics_planes;
  pending.readback.record(ctx, cb, std::span(images).first(count));
}

void RunRecorder::submitted(uint32_t slot, uint64_t submission, CpuTimes const& times) {
  if (!enabled()) return;
  auto& pending = slots_.at(slot);
  pending.submission = submission;
  pending.times = times;
  pending.active = true;
}

void RunRecorder::collect(Context const& ctx, uint32_t slot) {
  if (!enabled()) return;
  auto& pending = slots_.at(slot);
  if (!pending.active) return;
  auto const& cpu = pending.times;
  std::array<QuerySample, Timestamps::count> samples{};
  if (pool_) {
    VkResult const status = vkGetQueryPoolResults(ctx.device(), pool_, stamps(slot).base,
        Timestamps::count, sizeof(samples), samples.data(), sizeof(QuerySample),
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (status != VK_NOT_READY) check_result(status, "vkGetQueryPoolResults");
  }
  uint32_t const frame = (config_.start_frame + pending.submission) % scene::Sequence::length;
  auto prefix = [&](std::string_view name) -> std::ostream& {
    return timings_ << run_id_ << ',' << pending.submission << ',' << frame << ',' << slot << ','
                    << extent_.width << ',' << extent_.height << ',' << name << ',';
  };
  double const bound = milliseconds(cpu.acquired, Clock::now());
  for (size_t i = 0; i < stage_names.size(); ++i) {
    auto t = elapsed(samples[2 * i], samples[2 * i + 1], valid_bits_, period_ns_, bound);
    auto& row = prefix(stage_names[i]);
    if (t.available()) row << t.ms;
    row << ",," << t.available() << ',' << t.reason << ',' << memory_bytes_ << '\n';
  }
  auto cpu_row = [&](char const* name, Clock::time_point start, Clock::time_point end) {
    prefix(name) << ',' << milliseconds(start, end) << ",1,," << memory_bytes_ << '\n';
  };
  cpu_row("cpu_fence_wait", cpu.before_wait, cpu.ready);
  cpu_row("cpu_acquire", cpu.before_acquire, cpu.acquired);
  cpu_row("cpu_record", cpu.acquired, cpu.recorded);
  cpu_row("cpu_present", cpu.before_present, cpu.presented);
  cpu_row("cpu_acquire_to_present", cpu.before_acquire, cpu.presented);
  if (!config_.performance) {
    auto const pixels = pending.readback.download(ctx);
    capture::export_frame(config_.directory, frames_, run_id_, pending.submission, frame,
                          pending.frame, pending.readback, pixels, pending.capture);
  }
  pending.active = false;
}

void RunRecorder::flush() {
  if (enabled()) timings_.flush();
  if (frames_.is_open()) frames_.flush();
}

void RunRecorder::shutdown(Context const& ctx) {
  vkDestroyQueryPool(ctx.device(), pool_, nullptr);
  pool_ = VK_NULL_HANDLE;
  for (auto& pending : slots_) pending.readback.shutdown(ctx);
  slots_.clear();
}

} // namespace gfx
