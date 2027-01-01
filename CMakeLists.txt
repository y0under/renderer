cmake_minimum_required(VERSION 3.25)
project(GameEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(Vulkan REQUIRED)

add_executable(app
  src/assets/ObjLoader.cc
  src/gfx/Buffer.cc
  src/gfx/Context.cc
  src/gfx/Depth.cc
  src/gfx/DescriptorSets.cc
  src/gfx/GBuffer.cc
  src/gfx/GeometryPass.cc
  src/gfx/Image.cc
  src/gfx/Mesh.cc
  src/gfx/Pipeline.cc
  src/gfx/Renderer.cc
  src/gfx/SceneUniforms.cc
  src/gfx/Swapchain.cc
  src/gfx/Upload.cc
  src/main.cc
  src/scene/Frame.cc
  src/math/Camera.cc)

target_include_directories(app PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(app PRIVATE
  glfw
  glm::glm
  Vulkan::Vulkan)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang|GNU")
  target_compile_options(app PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -pedantic-errors)
endif()


# ---- Shaders (GLSL -> SPIR-V) ------------------------------------------------

find_program(GLSLC glslc HINTS ENV VULKAN_SDK PATH_SUFFIXES bin)
if (NOT GLSLC)
  message(FATAL_ERROR "glslc not found. Ensure Vulkan SDK is installed and glslc is in PATH.")
endif()

set(SHADER_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set(SHADER_BIN_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders/compiled)
file(MAKE_DIRECTORY ${SHADER_BIN_DIR})

set(SHADERS mesh.vert mesh.frag geometry.vert geometry.frag)
foreach(shader IN LISTS SHADERS)
  set(output "${SHADER_BIN_DIR}/${shader}.spv")
  add_custom_command(OUTPUT "${output}"
    COMMAND "${GLSLC}" --target-env=vulkan1.1 "${SHADER_SRC_DIR}/${shader}" -o "${output}"
    DEPENDS "${SHADER_SRC_DIR}/${shader}"
    VERBATIM)
  list(APPEND SPIRV_FILES "${output}")
endforeach()
add_custom_target(shaders ALL DEPENDS ${SPIRV_FILES})
add_dependencies(app shaders)
target_compile_definitions(app PRIVATE GFX_SHADER_DIR="${SHADER_BIN_DIR}")

include(CTest)
if (BUILD_TESTING)
  add_executable(frame_test tests/FrameTest.cc src/scene/Frame.cc)
  target_include_directories(frame_test PRIVATE src)
  target_link_libraries(frame_test PRIVATE glm::glm)
  add_test(NAME submitted_scene COMMAND frame_test)

  add_executable(options_test tests/OptionsTest.cc)
  target_include_directories(options_test PRIVATE src)
  add_test(NAME preview_options COMMAND options_test)

  add_executable(camera_test tests/CameraTest.cc src/math/Camera.cc)
  target_include_directories(camera_test PRIVATE src)
  target_link_libraries(camera_test PRIVATE glm::glm)
  add_test(NAME camera_projection COMMAND camera_test)

  add_executable(obj_loader_test tests/ObjLoaderTest.cc src/assets/ObjLoader.cc)
  target_include_directories(obj_loader_test PRIVATE src)
  target_link_libraries(obj_loader_test PRIVATE glm::glm)
  add_test(NAME obj_normals COMMAND obj_loader_test
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/missing_normals.obj")

  add_executable(cube_test tests/CubeTest.cc src/assets/ObjLoader.cc)
  target_include_directories(cube_test PRIVATE src)
  target_link_libraries(cube_test PRIVATE glm::glm)
  add_test(NAME cube_winding COMMAND cube_test "${CMAKE_CURRENT_SOURCE_DIR}/assets/model.obj")
endif()
