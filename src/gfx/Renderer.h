#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

#include "gfx/Depth.h"
#include "gfx/GeometryPass.h"
#include "gfx/OilPass.h"
#include "gfx/RunRecorder.h"
#include "gfx/View.h"
#include "scene/Frame.h"

struct GLFWwindow;

namespace gfx {

class Context;
class Swapchain;
struct Meshes;

enum class FrameResult {
  presented,
  recreate_before_submit,
  recreate_after_submit,
};

class Renderer {
public:
  Renderer() = default;
  ~Renderer();

  Renderer(Renderer const&) = delete;
  Renderer& operator=(Renderer const&) = delete;

  std::uint64_t submitted_count() const { return history_.submitted_count(); }

  void init(Context const& ctx, Swapchain const& sc, bool use_gbuffer, Method method, OilSettings settings,
            RunConfig const& config);
  void finish_recording(Context const& ctx);
  void shutdown(Context const& ctx) noexcept;

  // Handle either recreation request before drawing again, once the window is drawable.
  [[nodiscard]] FrameResult draw_frame(Context const& ctx, Swapchain const& sc,
                                       Meshes const& meshes, scene::Frame frame, View view);
  void recreate_swapchain_dependent(Context const& ctx, GLFWwindow* window, Swapchain& sc);

private:
  void create_command_pool(Context const& ctx);

  void allocate_command_buffers(Context const& ctx, std::size_t count);
  void free_command_buffers(Context const& ctx);

  void create_sync(Context const& ctx, std::size_t image_count);
  void destroy_sync(Context const& ctx);

  void create_targets(Context const& ctx, Swapchain const& sc);
  void create_display_sets(Context const& ctx);
  void bind_display(Context const& ctx, uint32_t slot, uint32_t binding, Image const& image);
  void destroy_targets(Context const& ctx);

  void record_command_buffer(Context const& ctx, VkCommandBuffer cb, Swapchain const& sc,
                             VkFramebuffer fb, Meshes const& meshes, scene::Frame const& frame,
                             View view);

  static constexpr std::uint32_t kMaxFramesInFlight = 2;

  VkCommandPool command_pool_ = VK_NULL_HANDLE;
  std::vector<VkCommandBuffer> command_buffers_;

  bool use_gbuffer_ = false;
  Depth preview_depth_;
  GeometryPass geometry_;
  Method method_ = Method::geometry;
  OilSettings settings_;
  OilPass oil_;
  RunRecorder recorder_;
  DescriptorSets display_sets_;
  VkSampler sampler_ = VK_NULL_HANDLE;
  Pipeline output_;
  std::vector<VkFramebuffer> framebuffers_;

  std::vector<VkSemaphore> image_available_;
  std::vector<VkSemaphore> render_finished_;
  std::vector<VkFence> in_flight_;

  std::uint32_t frame_index_ = 0;
  scene::History history_;
};

} // namespace gfx
