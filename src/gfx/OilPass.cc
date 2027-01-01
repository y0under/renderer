#include "gfx/OilPass.h"

#include "gfx/Context.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace gfx {

namespace {

struct alignas(16) PaintObject {
  glm::mat4 local_from_clip;
  glm::vec4 axis_noise;
  glm::uvec4 info;
};

struct alignas(16) PaintParams {
  OilSettings settings;
  glm::uvec4 frame;
  std::array<PaintObject, 16> objects;
};
static_assert(sizeof(PaintObject) == 96 && offsetof(PaintParams, objects) == 80);

PaintParams pack(scene::Frame const& frame, OilSettings settings, uint32_t height) {
  float const scale = height / 1080.0f;
  settings.brush *= glm::vec4(scale, scale, scale, 1.0f);
  PaintParams data{};
  data.settings = settings;
  data.frame = {frame.seed, static_cast<uint32_t>(frame.objects.size()), 0, 0};
  for (size_t i = 0; i < frame.objects.size(); ++i) {
    auto const& obj = frame.objects[i];
    float const angle = 2 * obj.material.fallback_angle;
    data.objects.at(i) = {
      glm::inverse(frame.vp * obj.model),
      {std::cos(angle), std::sin(angle), obj.material.noise_scale, 0},
      {obj.id, 0, 0, 0}
    };
  }
  return data;
}

void create_map(Context const& ctx, Image& image, VkExtent2D extent, VkFormat format) {
  constexpr VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  Image::choose_format(ctx, extent, usage, {format});
  image.init_2d(ctx, extent, format, usage, VK_IMAGE_ASPECT_COLOR_BIT);
}

} // namespace

void OilPass::init(Context const& ctx, GeometryPass const& geometry, uint32_t slots, VkSampler sampler,
                   Method method) {
  method_ = method;
  if (method == Method::geometry) return;
  if (!ctx.graphics_supports_compute()) {
    throw std::runtime_error("Compute is unavailable on the graphics queue. Use --view color");
  }
  VkPhysicalDeviceProperties p{};
  vkGetPhysicalDeviceProperties(ctx.physical_device(), &p);
  auto const& limits = p.limits;
  std::fprintf(stderr, "[oil] storageImages/stage=%u groups=%ux%u\n", limits.maxPerStageDescriptorStorageImages,
               limits.maxComputeWorkGroupCount[0], limits.maxComputeWorkGroupCount[1]);

  slots_.resize(slots);
  if (method == Method::copy) {
    copy_.init(ctx, "copy.comp", slots, 1, 1);
  } else {
    gradient_.init(ctx, "gradient.comp", slots, 2, 1);
    tensor_.init(ctx, "tensor.comp", slots, 2, 1);
    attributes_.init(ctx, "attributes.comp", slots, 2, 1, true);
    noise_.init(ctx, "noise.comp", slots, 2, 1, true);
    height_.init(ctx, "height.comp", slots, 3, 1, true);
    compose_.init(ctx, "compose.comp", slots, 3, 2, true);
  }
  for (uint32_t i = 0; i < slots; ++i) {
    auto const& g = geometry.targets(i);
    auto& maps = slots_[i].maps;
    if (method == Method::copy) {
      create_map(ctx, maps[result], g.extent(), VK_FORMAT_R16G16B16A16_SFLOAT);
      copy_.bind(ctx, i, sampler, {&g.image(GBuffer::color)}, {&maps[result]});
      continue;
    }
    auto const* id = &g.image(GBuffer::id);
    for (auto map : {result, gradient, tensor, attributes, lighting}) {
      create_map(ctx, maps[map], g.extent(), VK_FORMAT_R16G16B16A16_SFLOAT);
    }
    for (auto map : {noise, height}) create_map(ctx, maps[map], g.extent(), VK_FORMAT_R32_SFLOAT);
    auto& params = slots_[i].uniform;
    params.init_uniform(ctx, sizeof(PaintParams));
    gradient_.bind(ctx, i, sampler, {&g.image(GBuffer::color), id}, {&maps[gradient]});
    tensor_.bind(ctx, i, sampler, {&maps[gradient], id}, {&maps[tensor]});
    attributes_.bind(ctx, i, sampler, {&maps[tensor], id}, {&maps[attributes]}, &params);
    noise_.bind(ctx, i, sampler, {&g.image(GBuffer::depth), id}, {&maps[noise]}, &params);
    height_.bind(ctx, i, sampler, {&maps[noise], &maps[attributes], id}, {&maps[height]}, &params);
    compose_.bind(ctx, i, sampler, {&g.image(GBuffer::color), &maps[height], id},
                  {&maps[result], &maps[lighting]}, &params);
  }
}

void OilPass::record(Context const& ctx, VkCommandBuffer cb, uint32_t slot, scene::Frame const& frame,
                     OilSettings const& settings, Timestamps stamps) {
  if (method_ == Method::copy) copy_.record(cb, slot);
  if (method_ == Method::oil) {
    auto const data = pack(frame, settings, image(slot, tensor).extent().height);
    slots_.at(slot).uniform.upload(ctx, &data, sizeof(data));
    auto dispatch = [&](Stage stage, ComputePass const& pass) {
      stamps.begin(cb, stage);
      pass.record(cb, slot);
      stamps.end(cb, stage);
    };
    stamps.begin(cb, Stage::paint);
    dispatch(Stage::gradient, gradient_);
    dispatch(Stage::tensor, tensor_);
    dispatch(Stage::attributes, attributes_);
    dispatch(Stage::noise, noise_);
    dispatch(Stage::height, height_);
    dispatch(Stage::compose, compose_);
    stamps.end(cb, Stage::paint);
  }
}

Image const& OilPass::display(uint32_t slot, View view) const {
  switch (view) {
  case View::gradient: return image(slot, gradient);
  case View::tensor: return image(slot, tensor);
  case View::axis:
  case View::width:
  case View::confidence: return image(slot, attributes);
  case View::noise: return image(slot, noise);
  case View::height: return image(slot, height);
  case View::paint_normal:
  case View::diffuse:
  case View::specular: return image(slot, lighting);
  default: return image(slot, result);
  }
}

void OilPass::shutdown(Context const& ctx) {
  copy_.shutdown(ctx);
  gradient_.shutdown(ctx);
  tensor_.shutdown(ctx);
  attributes_.shutdown(ctx);
  noise_.shutdown(ctx);
  height_.shutdown(ctx);
  compose_.shutdown(ctx);
  for (auto& slot : slots_) {
    slot.uniform.shutdown(ctx);
    for (auto& image : slot.maps) image.shutdown(ctx);
  }
  slots_.clear();
}

} // namespace gfx
