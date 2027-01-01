#include "gfx/Renderer.h"

#include "gfx/Context.h"
#include "gfx/Mesh.h"
#include "gfx/Swapchain.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

namespace gfx {

namespace {

[[noreturn]] void fail(char const* msg) { throw std::runtime_error(msg); }
[[noreturn]] void fail(std::string const& msg) { throw std::runtime_error(msg); }

void vk_check(VkResult r, char const* what) {
  if (r != VK_SUCCESS) {
    fail(std::string("Vulkan error: ") + what + " (" + std::to_string(static_cast<int>(r)) + ")");
  }
}

} // namespace

Renderer::~Renderer() {
}

void Renderer::init(Context const& ctx, Swapchain const& sc, bool use_gbuffer, Method method,
                    RunConfig const& config) {
  method_ = method;
  settings_ = config.paint;
  use_gbuffer_ = use_gbuffer;
  recorder_.init(ctx, kMaxFramesInFlight, sc.extent(), config);
  create_command_pool(ctx);
  allocate_command_buffers(ctx, kMaxFramesInFlight);
  create_targets(ctx, sc);
  create_sync(ctx, sc.images().size());
}

void Renderer::finish_recording(Context const& ctx) {
  if (!recorder_.enabled()) return;
  vk_check(vkWaitForFences(ctx.device(), kMaxFramesInFlight, in_flight_.data(), VK_TRUE, UINT64_MAX),
           "vkWaitForFences(recording)");
  for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
    recorder_.collect(ctx, (frame_index_ + i) % kMaxFramesInFlight);
  }
  recorder_.flush();
}

void Renderer::shutdown(Context const& ctx) noexcept {
  if (ctx.device() == VK_NULL_HANDLE) {
    return;
  }

  // Teardown must still release the resources if the device was lost.
  VkResult const idle = vkDeviceWaitIdle(ctx.device());
  if (idle != VK_SUCCESS) {
    std::fprintf(stderr, "vkDeviceWaitIdle during shutdown failed (%d)\n", static_cast<int>(idle));
  }

  destroy_sync(ctx);
  recorder_.shutdown(ctx);
  destroy_targets(ctx);
  free_command_buffers(ctx);

  if (command_pool_ != VK_NULL_HANDLE) {
    vkDestroyCommandPool(ctx.device(), command_pool_, nullptr);
    command_pool_ = VK_NULL_HANDLE;
  }

  frame_index_ = 0;
  history_ = {};
}

void Renderer::create_command_pool(Context const& ctx) {
  VkCommandPoolCreateInfo ci{};
  ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
  ci.queueFamilyIndex = ctx.graphics_queue_family();
  ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

  vk_check(vkCreateCommandPool(ctx.device(), &ci, nullptr, &command_pool_), "vkCreateCommandPool");
}

void Renderer::allocate_command_buffers(Context const& ctx, std::size_t count) {
  if (count == 0U) {
    fail("allocate_command_buffers: count == 0");
  }

  command_buffers_.assign(count, VK_NULL_HANDLE);

  VkCommandBufferAllocateInfo ai{};
  ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
  ai.commandPool = command_pool_;
  ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount = static_cast<uint32_t>(count);

  vk_check(vkAllocateCommandBuffers(ctx.device(), &ai, command_buffers_.data()), "vkAllocateCommandBuffers");
}

void Renderer::free_command_buffers(Context const& ctx) {
  if (command_pool_ == VK_NULL_HANDLE || command_buffers_.empty()) {
    command_buffers_.clear();
    return;
  }

  vkFreeCommandBuffers(ctx.device(), command_pool_, static_cast<uint32_t>(command_buffers_.size()), command_buffers_.data());
  command_buffers_.clear();
}

void Renderer::create_sync(Context const& ctx, std::size_t image_count) {
  image_available_.assign(kMaxFramesInFlight, VK_NULL_HANDLE);
  render_finished_.assign(image_count, VK_NULL_HANDLE);
  in_flight_.assign(kMaxFramesInFlight, VK_NULL_HANDLE);

  VkSemaphoreCreateInfo sci{};
  sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

  VkFenceCreateInfo fci{};
  fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
  fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;

  for (std::uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
    vk_check(vkCreateSemaphore(ctx.device(), &sci, nullptr, &image_available_[i]), "vkCreateSemaphore(image_available)");
    vk_check(vkCreateFence(ctx.device(), &fci, nullptr, &in_flight_[i]), "vkCreateFence(in_flight)");
  }

  // Present may still be waiting after the submission fence has signaled.
  // Reuse a present semaphore only when its image has been acquired again.
  for (auto& semaphore : render_finished_) {
    vk_check(vkCreateSemaphore(ctx.device(), &sci, nullptr, &semaphore), "vkCreateSemaphore(render_finished)");
  }
}

void Renderer::destroy_sync(Context const& ctx) {
  for (auto& f : in_flight_) {
    if (f != VK_NULL_HANDLE) {
      vkDestroyFence(ctx.device(), f, nullptr);
      f = VK_NULL_HANDLE;
    }
  }
  for (auto& s : render_finished_) {
    if (s != VK_NULL_HANDLE) {
      vkDestroySemaphore(ctx.device(), s, nullptr);
      s = VK_NULL_HANDLE;
    }
  }
  for (auto& s : image_available_) {
    if (s != VK_NULL_HANDLE) {
      vkDestroySemaphore(ctx.device(), s, nullptr);
      s = VK_NULL_HANDLE;
    }
  }
  in_flight_.clear();
  render_finished_.clear();
  image_available_.clear();
}

void Renderer::bind_display(Context const& ctx, uint32_t slot, uint32_t binding, Image const& image) {
  VkDescriptorImageInfo info{sampler_, image.view(), image.read_layout()};
  VkWriteDescriptorSet write{};
  write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  write.dstSet = display_sets_.at(slot);
  write.dstBinding = binding;
  write.descriptorCount = 1;
  write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  write.pImageInfo = &info;
  vkUpdateDescriptorSets(ctx.device(), 1, &write, 0, nullptr);
}

void Renderer::create_display_sets(Context const& ctx) {
  VkSamplerCreateInfo ci{};
  ci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
  ci.magFilter = ci.minFilter = VK_FILTER_NEAREST;
  ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  ci.addressModeU = ci.addressModeV = ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vk_check(vkCreateSampler(ctx.device(), &ci, nullptr, &sampler_), "vkCreateSampler(display)");

  oil_.init(ctx, geometry_, kMaxFramesInFlight, sampler_, method_);
  display_sets_.init(ctx, kMaxFramesInFlight, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                     GBuffer::count + 1, VK_SHADER_STAGE_FRAGMENT_BIT);
  for (uint32_t slot = 0; slot < kMaxFramesInFlight; ++slot) {
    auto const& target = geometry_.targets(slot);
    for (uint32_t binding = 0; binding < GBuffer::count; ++binding) {
      auto const a = static_cast<GBuffer::Attachment>(binding);
      bind_display(ctx, slot, binding, target.image(a));
    }
    bind_display(ctx, slot, GBuffer::count, target.image(GBuffer::color));
  }
}

void Renderer::create_targets(Context const& ctx, Swapchain const& sc) {
  std::array const colors{sc.image_format()};
  if (use_gbuffer_) {
    geometry_.init(ctx, sc.extent(), kMaxFramesInFlight);
    create_display_sets(ctx);
    recorder_.targets(geometry_, oil_, submitted_count());
    output_.init(ctx, Pass::display, colors, VK_FORMAT_UNDEFINED, display_sets_.layout());
  } else {
    preview_depth_.init(ctx, sc);
    output_.init(ctx, Pass::preview, colors, preview_depth_.format());
  }

  framebuffers_.reserve(sc.image_views().size());
  for (auto const view : sc.image_views()) {
    std::array const views{view, preview_depth_.view()};
    framebuffers_.push_back(output_.create_framebuffer(ctx, sc.extent(),
        std::span(views).first(use_gbuffer_ ? 1 : 2)));
  }
}

void Renderer::destroy_targets(Context const& ctx) {
  for (auto const fb : framebuffers_) vkDestroyFramebuffer(ctx.device(), fb, nullptr);
  framebuffers_.clear();
  output_.shutdown(ctx);
  display_sets_.shutdown(ctx);
  oil_.shutdown(ctx);
  vkDestroySampler(ctx.device(), sampler_, nullptr);
  sampler_ = VK_NULL_HANDLE;
  geometry_.shutdown(ctx);
  preview_depth_.shutdown(ctx);
}

void Renderer::record_command_buffer(Context const& ctx, VkCommandBuffer cb, Swapchain const& sc,
                                     VkFramebuffer fb, Meshes const& meshes, scene::Frame const& frame,
                                     View view) {
  VkCommandBufferBeginInfo bi{};
  bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  vk_check(vkBeginCommandBuffer(cb, &bi), "vkBeginCommandBuffer");

  auto const stamps = recorder_.stamps(frame_index_);
  stamps.reset(cb);
  stamps.begin(cb, Stage::total);
  auto const layout = output_.pipeline_layout();
  if (use_gbuffer_) {
    stamps.begin(cb, Stage::geometry);
    geometry_.record(ctx, cb, frame_index_, meshes, frame, history_.previous(frame));
    stamps.end(cb, Stage::geometry);
    oil_.record(ctx, cb, frame_index_, frame, settings_, stamps);
    stamps.begin(cb, Stage::display);
    // The fence for this slot has signaled. Only the selected map is sampled.
    if (view >= View::copy) {
      bind_display(ctx, frame_index_, GBuffer::count, oil_.display(frame_index_, view));
    }
    auto const set = display_sets_.at(frame_index_);
    output_.begin(cb, fb, sc.extent(), std::array{VkClearValue{}});
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
    vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(view), &view);
    vkCmdDraw(cb, 3, 1, 0, 0);
  } else {
    VkClearValue clears[2]{};
    clears[0].color = {{0.05f, 0.05f, 0.10f, 1.0f}};
    clears[1].depthStencil.depth = 1.0f;
    output_.begin(cb, fb, sc.extent(), clears);
    for (auto const& object : frame.objects) {
      glm::mat4 const mvp = frame.vp * object.model;
      vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(mvp), &mvp);
      meshes.get(object.shape).draw(cb);
    }
  }
  vkCmdEndRenderPass(cb);
  stamps.end(cb, Stage::display);
  stamps.end(cb, Stage::total);
  if (recorder_.enabled()) {
    recorder_.record(ctx, cb, frame_index_, submitted_count(), frame, geometry_, oil_);
  }
  vk_check(vkEndCommandBuffer(cb), "vkEndCommandBuffer");
}

void Renderer::recreate_swapchain_dependent(Context const& ctx, GLFWwindow* window, Swapchain& sc) {
  vk_check(vkDeviceWaitIdle(ctx.device()), "vkDeviceWaitIdle");
  finish_recording(ctx);
  destroy_targets(ctx);
  history_.invalidate();
  sc.recreate(ctx, window);
  if (render_finished_.size() != sc.images().size()) {
    destroy_sync(ctx);
    create_sync(ctx, sc.images().size());
  }
  create_targets(ctx, sc);
}

FrameResult Renderer::draw_frame(Context const& ctx, Swapchain const& sc,
                                 Meshes const& meshes, scene::Frame frame, View view) {
  frame.validate();
  CpuTimes cpu{};
  cpu.before_wait = Clock::now();
  auto const slot = frame_index_;
  VkFence const fence = in_flight_.at(frame_index_);
  vk_check(vkWaitForFences(ctx.device(), 1, &fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
  cpu.ready = Clock::now();
  recorder_.collect(ctx, slot);

  uint32_t image_index = 0;
  cpu.before_acquire = Clock::now();
  VkResult acq = vkAcquireNextImageKHR(
    ctx.device(),
    sc.handle(),
    UINT64_MAX,
    image_available_.at(frame_index_),
    VK_NULL_HANDLE,
    &image_index
  );

  if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
    return FrameResult::recreate_before_submit;
  }

  if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) {
    fail(std::string("vkAcquireNextImageKHR failed: ") + std::to_string(static_cast<int>(acq)));
  }

  VkCommandBuffer cb = command_buffers_.at(frame_index_);
  cpu.acquired = Clock::now();
  vk_check(vkResetCommandBuffer(cb, 0), "vkResetCommandBuffer");
  record_command_buffer(ctx, cb, sc, framebuffers_.at(image_index), meshes, frame, view);
  cpu.recorded = Clock::now();

  VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

  VkSubmitInfo si{};
  si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
  si.waitSemaphoreCount = 1;
  si.pWaitSemaphores = &image_available_.at(frame_index_);
  si.pWaitDstStageMask = &wait_stage;
  si.commandBufferCount = 1;
  si.pCommandBuffers = &cb;
  si.signalSemaphoreCount = 1;
  si.pSignalSemaphores = &render_finished_.at(image_index);

  // An out-of-date acquire skips submission and must leave this fence signaled.
  vk_check(vkResetFences(ctx.device(), 1, &fence), "vkResetFences");
  vk_check(vkQueueSubmit(ctx.graphics_queue(), 1, &si, fence), "vkQueueSubmit");
  history_.commit(std::move(frame));
  frame_index_ = (frame_index_ + 1U) % kMaxFramesInFlight;

  VkPresentInfoKHR pi{};
  pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
  pi.waitSemaphoreCount = 1;
  pi.pWaitSemaphores = &render_finished_.at(image_index);
  VkSwapchainKHR sc_handle = sc.handle();
  pi.swapchainCount = 1;
  pi.pSwapchains = &sc_handle;
  pi.pImageIndices = &image_index;

  cpu.before_present = Clock::now();
  VkResult pres = vkQueuePresentKHR(ctx.present_queue(), &pi);
  cpu.presented = Clock::now();
  recorder_.submitted(slot, submitted_count() - 1, cpu);
  if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR ||
      (pres == VK_SUCCESS && acq == VK_SUBOPTIMAL_KHR)) {
    return FrameResult::recreate_after_submit;
  }

  if (pres != VK_SUCCESS) {
    fail(std::string("vkQueuePresentKHR failed: ") + std::to_string(static_cast<int>(pres)));
  }

  return FrameResult::presented;
}

} // namespace gfx
