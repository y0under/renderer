#include "gfx/SceneUniforms.h"

#include "gfx/Context.h"

#include <stdexcept>

namespace gfx {

SceneData SceneData::pack(scene::Frame const& current, scene::Frame const* previous) {
  SceneData data{};
  if (current.objects.size() > data.objects.size()) {
    throw std::length_error("Too many objects for the scene uniform buffer");
  }
  data.vp = current.vp;
  data.previous_vp = previous ? previous->vp : current.vp;
  data.light = glm::vec4(current.light, 0.0f);
  for (std::size_t i = 0; i < current.objects.size(); ++i) {
    auto const& obj = current.objects[i];
    auto const* old = previous ? previous->find(obj.id) : nullptr;
    bool const valid = old && old->shape == obj.shape && !obj.teleported;
    data.objects[i] = {
      obj.model, valid ? old->model : obj.model,
      glm::vec4(obj.material.color, obj.material.noise_scale),
      {obj.id, static_cast<uint32_t>(obj.material.surface), valid ? 1u : 0u, current.seed}
    };
  }
  return data;
}

void SceneUniforms::init(Context const& ctx, uint32_t slots) {
  descriptors_.init(ctx, slots, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT);
  buffers_.resize(slots);
  for (uint32_t i = 0; i < slots; ++i) {
    buffers_[i].init_uniform(ctx, sizeof(SceneData));
    VkDescriptorBufferInfo info{buffers_[i].handle(), 0, sizeof(SceneData)};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = descriptors_.at(i);
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.descriptorCount = 1;
    write.pBufferInfo = &info;
    vkUpdateDescriptorSets(ctx.device(), 1, &write, 0, nullptr);
  }
}

VkDescriptorSet SceneUniforms::upload(Context const& ctx, uint32_t slot, scene::Frame const& current,
                                     scene::Frame const* previous) {
  auto const data = SceneData::pack(current, previous);
  buffers_.at(slot).upload(ctx, &data, sizeof(data));
  return descriptors_.at(slot);
}

void SceneUniforms::shutdown(Context const& ctx) {
  descriptors_.shutdown(ctx);
  for (auto& buffer : buffers_) buffer.shutdown(ctx);
  buffers_.clear();
}

} // namespace gfx
