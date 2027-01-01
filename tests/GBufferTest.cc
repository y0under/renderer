#include "gfx/GlfwVulkan.h"

#include "gfx/Context.h"
#include "gfx/GeometryPass.h"
#include "gfx/Mesh.h"
#include "gfx/Upload.h"
#include "math/Camera.h"

#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace {

using G = gfx::GBuffer;
constexpr int width = 160, height = 120;
constexpr int center = (height / 2) * width + width / 2;
constexpr size_t stride = width * height * 16; // enough even for RGBA32F

void require(bool ok, char const* message) {
  if (!ok) throw std::runtime_error(message);
}

struct Fixture {
  gfx::Context ctx;
  gfx::Meshes meshes;
  gfx::GeometryPass geometry;
  gfx::Buffer buffer;
  std::vector<std::byte> bytes;
  uint32_t slot = 0;

  ~Fixture() {
    if (!ctx.device()) return;
    vkDeviceWaitIdle(ctx.device());
    buffer.shutdown(ctx);
    geometry.shutdown(ctx);
    meshes.quad.shutdown(ctx);
  }

  void init(GLFWwindow* window) {
    ctx.init(window, {});
    meshes.quad.init_quad(ctx, ctx.uploader());
    geometry.init(ctx, {width, height}, 2);
    bytes.resize(stride * G::count);
    buffer.init(ctx, bytes.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  }

  void draw(scene::Frame const& frame, scene::Frame const* previous) {
    slot ^= 1;
    auto const& targets = geometry.targets(slot);
    auto cb = ctx.uploader().begin(ctx);
    geometry.record(ctx, cb, slot, meshes, frame, previous);
    for (uint32_t i = 0; i < G::count; ++i) {
      auto const a = static_cast<G::Attachment>(i);
      VkImageMemoryBarrier b{};
      b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
      b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
      b.oldLayout = G::read_layout(a);
      b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      b.image = targets.image(a).image();
      b.subresourceRange = {a == G::depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           0, 0, nullptr, 0, nullptr, 1, &b);
      VkBufferImageCopy region{};
      region.bufferOffset = stride * i;
      region.imageSubresource = {b.subresourceRange.aspectMask, 0, 0, 1};
      region.imageExtent = {width, height, 1};
      vkCmdCopyImageToBuffer(cb, b.image, b.newLayout, buffer.handle(), 1, &region);
    }
    VkBufferMemoryBarrier host{};
    host.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    host.srcQueueFamilyIndex = host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    host.buffer = buffer.handle();
    host.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 0, nullptr, 1, &host, 0, nullptr);
    ctx.uploader().end_and_submit(ctx, cb);
    buffer.download(ctx, bytes.data(), bytes.size());
  }

  template<typename T>
  T read(G::Attachment a, int pixel = center) const {
    T value;
    std::memcpy(&value, bytes.data() + stride * a + pixel * sizeof(T), sizeof(T));
    return value;
  }

  glm::vec4 rgba(G::Attachment a, int pixel = center) const {
    if (geometry.targets(slot).image(a).format() == VK_FORMAT_R32G32B32A32_SFLOAT) {
      return read<glm::vec4>(a, pixel);
    }
    auto const halves = read<glm::uvec2>(a, pixel);
    return {glm::unpackHalf2x16(halves.x), glm::unpackHalf2x16(halves.y)};
  }

  float depth(int pixel = center) const {
    return geometry.targets(slot).image(G::depth).format() == VK_FORMAT_D32_SFLOAT
        ? read<float>(G::depth, pixel) : read<uint16_t>(G::depth, pixel) / 65535.f;
  }
};

// At z=0 the camera sees 20 pixels per world unit along either axis.
scene::Frame plane(glm::vec2 camera = {}, glm::vec2 object = {}, float tilt = 0.f) {
  math::Camera cam;
  cam.set_perspective(glm::radians(90.f), 0.1f, 100.f);
  glm::vec3 const target(camera, 0);
  cam.set_look_at(target + glm::vec3(0, 0, 3), target, {0, 1, 0});
  scene::Frame f;
  f.vp = cam.view_projection(float(width) / height);
  auto model = glm::translate(glm::mat4(1), glm::vec3(object, 0));
  model = glm::rotate(model, tilt, {0, 1, 0});
  f.objects.push_back({17, scene::Shape::quad, glm::scale(model, glm::vec3(4)),
                       {glm::vec3(1), scene::Surface::checker}});
  return f;
}

void check_attachments(Fixture& gpu) {
  auto const base = plane();
  gpu.draw(base, nullptr);
  require(gpu.read<uint32_t>(G::id, 0) == 0 && gpu.depth(0) == 1.f &&
          gpu.rgba(G::normal, 0).w == 0 && gpu.read<glm::vec2>(G::motion, 0) == glm::vec2(0),
          "Clear values for undrawn pixels");
  require(gpu.read<uint32_t>(G::id) == 17 && gpu.rgba(G::normal) == glm::vec4(0, 0, 1, 0),
          "First draw has local normal and no previous transform");
  float const far_depth = gpu.depth();
  auto pair = base;
  auto front = base.objects[0];
  front.id = 32;
  front.material = {{1, 0, 0}, scene::Surface::shaded};
  front.model[3].z = 1;
  pair.objects.insert(pair.objects.begin(), front);
  pair.light = {0, 0, 1};
  gpu.draw(pair, &base);
  require(gpu.read<uint32_t>(G::id) == 32 && gpu.depth() < far_depth &&
          gpu.rgba(G::color) == glm::vec4(1, 0, 0, 1) && gpu.rgba(G::normal).w == 0,
          "New red foreground must occlude the draw behind it");
  std::reverse(pair.objects.begin(), pair.objects.end());
  pair.light = {0, 0, -1};
  gpu.draw(pair, &pair);
  require(gpu.rgba(G::color).r < 0.2f && gpu.rgba(G::normal).w == 1, "Directional lighting");
  auto behind = base;
  behind.objects[0].model[3].z = 4;
  auto outside = plane({}, {10, 0});
  for (auto const* invalid : {&behind, &outside}) {
    gpu.draw(base, invalid);
    require(gpu.rgba(G::normal).w == -1 && gpu.read<glm::vec2>(G::motion) == glm::vec2(0),
            "Reject previous positions behind the camera or outside the viewport");
  }
}

// Intersect each CPU pixel ray with local z=0 and project it into the old frame.
// This also checks the half-pixel convention when the previous transform is tilted.
void compare(Fixture& gpu, char const* name, scene::Frame const& current, scene::Frame const& previous,
             glm::vec2 const* expected) {
  gpu.draw(current, &previous);
  auto const inverse = glm::inverse(glm::dmat4(current.vp) * glm::dmat4(current.objects[0].model));
  auto const old = glm::dmat4(previous.vp) * glm::dmat4(previous.objects[0].model);
  glm::dvec2 const size(width, height);
  double maximum = 0;
  int checked = 0;
  for (int i = 0; i < width * height; ++i) {
    if (gpu.read<uint32_t>(G::id, i) != 17) continue;
    glm::dvec2 const p(i % width + 0.5, i / width + 0.5);
    auto const near = inverse * glm::dvec4(2.0 * p / size - 1.0, 0, 1);
    auto const point = near - inverse[2] * (near.z / inverse[2].z);
    glm::dvec4 const local = point / point.w;
    glm::dvec4 const clip = old * local;
    auto const q = (glm::dvec2(clip) / clip.w + 1.0) * 0.5 * size;
    auto const motion = glm::dvec2(gpu.read<glm::vec2>(G::motion, i)) * size;
    double const error = glm::length(q - p - motion);
    require(std::isfinite(error), "Nonfinite displacement");
    maximum = std::max(maximum, error);
    require(gpu.rgba(G::normal, i) == glm::vec4(0, 0, 1, 1), "Expected a valid local +Z normal");
    if (expected) require(glm::length(motion - glm::dvec2(*expected)) < 0.001, "Translation sign or scale");
    glm::dvec2 const cell = glm::dvec2(local) * 10.0 + glm::dvec2(6, 4);
    double const pattern = glm::mod(std::floor(cell.x) + std::floor(cell.y), 2.0);
    if (glm::all(glm::greaterThan(glm::abs(cell - glm::round(cell)), glm::dvec2(0.001)))) {
      require(gpu.rgba(G::color, i).r == 0.25 + 0.75 * pattern, "Checker pixel center");
    }
    ++checked;
  }
  std::printf("%s samples=%d maxErrorPx=%.8f\n", name, checked, maximum);
  require(checked > 1000 && maximum < 0.001, "Projection differs from CPU reference");
}

void run(GLFWwindow* window) {
  Fixture gpu;
  gpu.init(window);
  check_attachments(gpu);
  auto const base = plane();
  glm::vec2 const zero(0), right(-8, 0), down(0, -6), camera(8, 6), combined(-4, -3);
  compare(gpu, "static", base, base, &zero);
  compare(gpu, "right", plane({}, {0.4f, 0}), base, &right);
  compare(gpu, "down", plane({}, {0, -0.3f}), base, &down);
  compare(gpu, "camera", plane({0.4f, -0.3f}), base, &camera);
  compare(gpu, "same direction", plane({0.2f, -0.15f}, {0.4f, -0.3f}), base, &combined);
  compare(gpu, "equal speed", plane({0.4f, -0.3f}, {0.4f, -0.3f}), base, &zero);
  compare(gpu, "perspective", plane({}, {}, 0.32f), plane({}, {}, -0.21f), nullptr);
}

} // namespace

int main() {
#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
  glfwInitVulkanLoader(vkGetInstanceProcAddr);
#endif
  if (!glfwInit()) return 1;
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  auto* window = glfwCreateWindow(width, height, "G-buffer test", nullptr, nullptr);
  int result = 0;
  try {
    require(window, "GLFW window creation failed");
    run(window);
  } catch (std::exception const& e) {
    std::fprintf(stderr, "G-buffer test failed: %s\n", e.what());
    result = 1;
  }
  glfwDestroyWindow(window);
  glfwTerminate();
  return result;
}
