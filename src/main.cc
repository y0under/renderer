#include "gfx/GlfwVulkan.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "Options.h"
#include "assets/ObjLoader.h"
#include "gfx/Context.h"
#include "gfx/Mesh.h"
#include "gfx/Renderer.h"
#include "gfx/Swapchain.h"
#include "math/Camera.h"
#include "scene/Sequence.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace {

[[noreturn]] void die(char const* msg) {
  std::fprintf(stderr, "%s\n", msg);
  std::fflush(stderr);
  std::exit(EXIT_FAILURE);
}

void set_glfw_callbacks() {
  glfwSetErrorCallback([](int code, char const* desc) {
    std::fprintf(stderr, "GLFW error (%d): %s\n", code, (desc != nullptr) ? desc : "(null)");
  });
}

bool drawable(GLFWwindow* window) {
  int width = 0;
  int height = 0;
  glfwGetFramebufferSize(window, &width, &height);
  return width > 0 && height > 0 && !glfwGetWindowAttrib(window, GLFW_ICONIFIED);
}

void update_angles(GLFWwindow* window, float dt, float& yaw, float& pitch) {
  float const speed = 1.5f; // rad/s

  if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) {
    yaw += speed * dt;
  }
  if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) {
    yaw -= speed * dt;
  }
  if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) {
    pitch += speed * dt;
  }
  if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) {
    pitch -= speed * dt;
  }

  float const limit = 1.4f;
  if (pitch > limit) {
    pitch = limit;
  }
  if (pitch < -limit) {
    pitch = -limit;
  }
}

float update_scale(GLFWwindow* window, float dt, float scale) {
  float const speed = 1.5f; // units per second (multiplicative-ish)
  float const factor = 1.0f + speed * dt;

  if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) {
    scale *= factor;
  }
  if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) {
    scale /= factor;
  }

  float const min_s = 0.01f;
  float const max_s = 1000.0f;

  if (scale < min_s) {
    scale = min_s;
  }
  if (scale > max_s) {
    scale = max_s;
  }

  return scale;
}

// Match the default cube's center and longest side without changing OBJ coordinates.
scene::ModelFit fit_model(assets::ObjIndexedMesh const& mesh) {
  auto lo = glm::make_vec3(mesh.vertices.front().pos);
  auto hi = lo;
  for (auto const& vertex : mesh.vertices) {
    auto const p = glm::make_vec3(vertex.pos);
    lo = glm::min(lo, p);
    hi = glm::max(hi, p);
  }

  auto const size = hi - lo;
  float const longest = std::max({size.x, size.y, size.z});
  float const scale = longest > 0.0f ? 2.0f / longest : 1.0f;
  auto const fit = glm::scale(glm::mat4(1.0f), glm::vec3(scale));
  return {glm::translate(fit, -0.5f * (lo + hi)), size.y * 0.5f * scale};
}

glm::mat4 make_model_matrix(float yaw, float pitch, float scale) {
  glm::mat4 model(1.0f);

  model = glm::scale(model, glm::vec3(scale, scale, scale));
  model = glm::rotate(model, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
  model = glm::rotate(model, pitch, glm::vec3(1.0f, 0.0f, 0.0f));

  return model;
}

scene::CameraOffset update_camera(GLFWwindow* window, scene::CameraOffset camera) {
  auto pressed = [window](int key) { return glfwGetKey(window, key) == GLFW_PRESS; };
  float const step = 1.5f * scene::Sequence::step_seconds;
  camera.yaw += step * (pressed(GLFW_KEY_RIGHT) - pressed(GLFW_KEY_LEFT));
  camera.elevation += step * (pressed(GLFW_KEY_UP) - pressed(GLFW_KEY_DOWN));
  camera.elevation = std::clamp(camera.elevation, -1.2f, 1.2f);
  camera.zoom = std::clamp(update_scale(window, scene::Sequence::step_seconds, camera.zoom), 0.25f, 4.0f);
  return camera;
}

struct RenderSession {
  gfx::Context ctx{};
  gfx::Swapchain sc{};
  gfx::Renderer rd{};
  gfx::Meshes meshes{};
  math::Camera cam{};
  scene::ModelFit fit;

  ~RenderSession() {
    // Renderer waits for the GPU before we release any referenced buffers.
    rd.shutdown(ctx);
    meshes.quad.shutdown(ctx);
    meshes.model.shutdown(ctx);
    sc.shutdown(ctx);
    // Context is destroyed last, while the GLFW window is still alive.
  }

  void init(GLFWwindow* window, Options const& options) {
    auto const om = assets::ObjLoader::load(options.model_path);
    fit = fit_model(om);

    std::fprintf(stderr, "Mode=%s, GLFW=%s, model=%s\n",
                 options.performance ? "performance" : "quality",
                 glfwGetVersionString(), options.model_path);
    ctx.init(window, {.enable_validation = !options.performance,
                      .enable_debug_utils = !options.performance});

    sc.init(ctx, window);
    if (options.width && (sc.extent().width != uint32_t(options.width) ||
                          sc.extent().height != uint32_t(options.height))) {
      throw std::runtime_error("Window system did not provide the requested framebuffer resolution");
    }
    bool const replay = options.sequence.id != scene::SceneId::preview;
    gfx::RunConfig run{.directory = options.output, .start_frame = options.start_frame,
                       .frames = options.frames, .performance = options.performance,
                       .sequence = options.sequence, .view = options.view, .paint = options.paint,
                       .model = options.model_path, .capture = options.capture};
    rd.init(ctx, sc, replay, options.method, run);
    if (replay) {
      meshes.quad.init_quad(ctx, ctx.uploader());
      auto const& seq = options.sequence;
      std::fprintf(stderr, "Scene=S%d view=%s start=%u seed=%u board=%d light=%u cut=%u dt=1/60\n",
                   int(seq.id) - int(scene::SceneId::S0), gfx::view_names[size_t(options.view)].data(),
                   options.start_frame, seq.seed, seq.board, seq.light_frame, seq.cut_frame);
    }

    std::vector<gfx::Vertex> verts;
    verts.reserve(om.vertices.size());
    for (auto const& v : om.vertices) {
      gfx::Vertex gv{};
      gv.pos[0] = v.pos[0];
      gv.pos[1] = v.pos[1];
      gv.pos[2] = v.pos[2];
      gv.normal[0] = v.normal[0];
      gv.normal[1] = v.normal[1];
      gv.normal[2] = v.normal[2];
      gv.uv[0] = v.uv[0];
      gv.uv[1] = v.uv[1];
      verts.push_back(gv);
    }

    meshes.model.init_from_data(ctx, ctx.uploader(), verts, om.indices);

    cam.set_perspective(60.0f * 3.1415926535f / 180.0f, 0.1f, 100.0f);
    cam.set_look_at(glm::vec3(1.8f, 1.2f, 2.8f),
                    glm::vec3(0.0f, 0.0f, 0.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f));
  }

  void run(GLFWwindow* window, Options const& options) {
    auto const& sequence = options.sequence;
    auto view = options.view;
    scene::CameraOffset camera;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float scale = 1.0f;
    float prev_time = static_cast<float>(glfwGetTime());

    bool recreate = false;
    while (!options.frames || rd.submitted_count() < options.frames) {
      glfwPollEvents();
      if (glfwWindowShouldClose(window)) {
        break;
      }
      // Some window systems retain a nonzero framebuffer while iconified.
      if (!drawable(window)) {
        glfwWaitEvents();
        prev_time = static_cast<float>(glfwGetTime());
        continue;
      }
      if (recreate) {
        rd.recreate_swapchain_dependent(ctx, window, sc);
        recreate = false;
      }

      float const now = static_cast<float>(glfwGetTime());
      float const dt = now - prev_time;
      prev_time = now;

      float const aspect = float(sc.extent().width) / sc.extent().height;
      scene::Frame frame;
      auto next_camera = camera;
      if (sequence.id == scene::SceneId::preview) {
        update_angles(window, dt, yaw, pitch);
        scale = update_scale(window, dt, scale);
        frame.vp = cam.view_projection(aspect);
        frame.objects.push_back({1, scene::Shape::model, make_model_matrix(yaw, pitch, scale) * fit.transform});
      } else if (!options.output.empty()) {
        frame = sequence.frame(options.start_frame + rd.submitted_count(), aspect, fit);
      } else {
        for (size_t i = 0; i < 6; ++i) {
          if (glfwGetKey(window, GLFW_KEY_1 + int(i)) == GLFW_PRESS) view = static_cast<gfx::View>(i);
        }
        if (options.method == gfx::Method::oil) {
          using enum gfx::View;
          static constexpr std::pair<int, gfx::View> keys[] = {
            {GLFW_KEY_7, oil}, {GLFW_KEY_8, axis}, {GLFW_KEY_9, width}, {GLFW_KEY_0, confidence},
            {GLFW_KEY_G, gradient}, {GLFW_KEY_T, tensor}, {GLFW_KEY_N, noise}, {GLFW_KEY_H, height},
            {GLFW_KEY_P, paint_normal}, {GLFW_KEY_D, diffuse}, {GLFW_KEY_S, specular}
          };
          for (auto [key, selected] : keys) {
            if (glfwGetKey(window, key) == GLFW_PRESS) view = selected;
          }
        } else if (options.method == gfx::Method::copy && glfwGetKey(window, GLFW_KEY_7) == GLFW_PRESS) {
          view = gfx::View::copy;
        }
        next_camera = update_camera(window, camera);
        frame = sequence.frame(options.start_frame + rd.submitted_count(), aspect, fit, next_camera);
      }
      auto const result = rd.draw_frame(ctx, sc, meshes, std::move(frame), view);
      if (result != gfx::FrameResult::recreate_before_submit) camera = next_camera;
      if (result != gfx::FrameResult::presented) {
        std::fprintf(stderr, "Swapchain recreation requested %s submit\n",
                     result == gfx::FrameResult::recreate_before_submit ? "before" : "after");
        recreate = true;
      }
    }
    rd.finish_recording(ctx);
    std::fprintf(stderr, "Submitted %llu frames\n", static_cast<unsigned long long>(rd.submitted_count()));
  }
};

} // namespace

int main(int argc, char** argv) {
  auto const options = parse_options(std::span(argv, argc).subspan(1));
  if (!options) {
    bool const help = argc == 2 && std::string_view(argv[1]) == "--help";
    std::fprintf(help ? stdout : stderr,
        "Usage: %s [--mode quality|performance] [--frames N] [--resolution WxH] [scene options] [--] [model.obj]\n"
        "Scene options: --scene S0..S5 [--start-frame 0..599] [--seed N]\n"
        "               [--no-board (S4)] [--light-frame N --cut-frame N (S5)]\n"
        "               [--method B0] [--brush-width 1..8] [--relief 0..32] [--gloss 0..1] [--paint-angle degrees]\n"
        "               [--output directory [--capture 0,60,180]]\n"
        "               [--view color|normal|motion|id|depth|validity|copy|gradient|tensor|axis|width|confidence|\n"
        "                       noise|height|paint-normal|diffuse|specular|oil]\n", argv[0]);
    return help ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  set_glfw_callbacks();

#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
  // Use the same loader for GLFW surface creation and the Vulkan instance.
  glfwInitVulkanLoader(vkGetInstanceProcAddr);
#endif
  if (glfwInit() == GLFW_FALSE) {
    die("glfwInit() failed.");
  }

  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  glfwWindowHint(GLFW_RESIZABLE, options->width ? GLFW_FALSE : GLFW_TRUE);
  if (options->width) {
#if defined(GLFW_SCALE_FRAMEBUFFER)
    glfwWindowHint(GLFW_SCALE_FRAMEBUFFER, GLFW_FALSE);
#elif defined(GLFW_COCOA_RETINA_FRAMEBUFFER)
    glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);
#endif
  }
  GLFWwindow* window = glfwCreateWindow(options->width ? options->width : 1280,
                                       options->height ? options->height : 720, "Renderer", nullptr, nullptr);
  if (window == nullptr) {
    glfwTerminate();
    die("glfwCreateWindow() failed.");
  }

  int result = EXIT_SUCCESS;
  try {
    RenderSession session{};
    session.init(window, *options);
    session.run(window, *options);
  } catch (std::exception const& e) {
    std::fprintf(stderr, "Renderer failed: %s\n", e.what());
    result = EXIT_FAILURE;
  }

  glfwDestroyWindow(window);
  glfwTerminate();
  return result;
}
