#include "gfx/GeometryPass.h"

#include "gfx/Mesh.h"

namespace gfx {

void GeometryPass::init(Context const& ctx, VkExtent2D extent, uint32_t slots) {
  auto const formats = GBuffer::choose_formats(ctx, extent);
  uniforms_.init(ctx, slots);
  pipeline_.init(ctx, Pass::geometry, formats.colors, formats.depth, uniforms_.layout());
  targets_.resize(slots);
  for (auto& target : targets_) {
    target.init(ctx, extent, formats, pipeline_);
  }
}

void GeometryPass::shutdown(Context const& ctx) {
  for (auto& target : targets_) target.shutdown(ctx);
  targets_.clear();
  pipeline_.shutdown(ctx);
  uniforms_.shutdown(ctx);
}

void GeometryPass::record(Context const& ctx, VkCommandBuffer cb, uint32_t slot, Meshes const& meshes,
                          scene::Frame const& current, scene::Frame const* previous) {
  auto const set = uniforms_.upload(ctx, slot, current, previous);
  auto const& target = targets(slot);
  std::array<VkClearValue, GBuffer::count> clears{}; // ID, motion and projection status start at zero.
  clears[GBuffer::color].color = {{0.038f, 0.054f, 0.075f, 1.0f}};
  clears[GBuffer::depth].depthStencil.depth = 1.0f;
  pipeline_.begin(cb, target.framebuffer(), target.extent(), clears);
  auto const layout = pipeline_.pipeline_layout();
  vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
  for (uint32_t i = 0; i < current.objects.size(); ++i) {
    vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(i), &i);
    meshes.get(current.objects[i].shape).draw(cb);
  }
  vkCmdEndRenderPass(cb);
}

} // namespace gfx
