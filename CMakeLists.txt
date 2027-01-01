cmake_minimum_required(VERSION 3.25)
project(GameEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(Vulkan REQUIRED)

add_library(renderer_core STATIC
  src/assets/ObjLoader.cc
  src/gfx/Buffer.cc
  src/gfx/ComputePass.cc
  src/gfx/Context.cc
  src/gfx/Depth.cc
  src/gfx/DescriptorSets.cc
  src/gfx/FrameExport.cc
  src/gfx/GBuffer.cc
  src/gfx/GeometryPass.cc
  src/gfx/Image.cc
  src/gfx/Mesh.cc
  src/gfx/OilPass.cc
  src/gfx/Pipeline.cc
  src/gfx/Readback.cc
  src/gfx/Renderer.cc
  src/gfx/RunRecorder.cc
  src/gfx/SceneUniforms.cc
  src/gfx/Swapchain.cc
  src/gfx/Upload.cc
  src/scene/Frame.cc
  src/scene/Sequence.cc
  src/math/Camera.cc)

target_include_directories(renderer_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(renderer_core PUBLIC
  glfw
  glm::glm
  Vulkan::Vulkan)

add_executable(app src/main.cc)
target_link_libraries(app PRIVATE renderer_core)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang|GNU")
  foreach(target IN ITEMS renderer_core app)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -pedantic-errors)
  endforeach()
endif()


# ---- Shaders (GLSL -> SPIR-V) ------------------------------------------------

find_program(GLSLC glslc HINTS ENV VULKAN_SDK PATH_SUFFIXES bin)
if (NOT GLSLC)
  message(FATAL_ERROR "glslc not found. Ensure Vulkan SDK is installed and glslc is in PATH.")
endif()

set(SHADER_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set(SHADER_BIN_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders/compiled)
file(MAKE_DIRECTORY ${SHADER_BIN_DIR})

function(compile_shader source binary)
  set(output "${SHADER_BIN_DIR}/${binary}.spv")
  add_custom_command(OUTPUT "${output}"
    COMMAND "${GLSLC}" --target-env=vulkan1.1 ${ARGN} "${SHADER_SRC_DIR}/${source}" -o "${output}"
    DEPENDS "${SHADER_SRC_DIR}/${source}" "${SHADER_SRC_DIR}/output.glsl" "${SHADER_SRC_DIR}/oil.glsl"
    VERBATIM)
  set(SPIRV_FILES ${SPIRV_FILES} "${output}" PARENT_SCOPE)
endfunction()

foreach(shader IN ITEMS mesh.vert mesh.frag geometry.vert geometry.frag display.vert display.frag
                        noise.comp height.comp)
  compile_shader(${shader} ${shader})
endforeach()
foreach(kernel IN ITEMS copy gradient tensor attributes compose)
  compile_shader(${kernel}.comp ${kernel}.comp -DPAINT_RGBA=rgba16f)
  compile_shader(${kernel}.comp ${kernel}.wide.comp -DPAINT_RGBA=rgba32f)
endforeach()
add_custom_target(shaders ALL DEPENDS ${SPIRV_FILES})
add_dependencies(renderer_core shaders)
target_compile_definitions(renderer_core PRIVATE GFX_SHADER_DIR="${SHADER_BIN_DIR}")

find_package(Git QUIET)
if (Git_FOUND)
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --verify HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE RENDERER_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  execute_process(COMMAND "${GIT_EXECUTABLE}" symbolic-ref -q HEAD
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" OUTPUT_VARIABLE RENDERER_REF
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ".git/HEAD" ".git/${RENDERER_REF}")
  endif()
endif()
target_compile_definitions(renderer_core PRIVATE
  RENDERER_REVISION="${RENDERER_REVISION}" RENDERER_BUILD="$<CONFIG>"
  RENDERER_PLATFORM="${CMAKE_SYSTEM_NAME} ${CMAKE_SYSTEM_VERSION}" RENDERER_SDK="${Vulkan_VERSION}")

include(CTest)
if (BUILD_TESTING)
  option(RENDERER_GPU_TESTS "Run G-buffer checks using a Vulkan device and GLFW display" OFF)
  if (RENDERER_GPU_TESTS)
    add_executable(gbuffer_test tests/GBufferTest.cc)
    target_link_libraries(gbuffer_test PRIVATE renderer_core)
    add_test(NAME gbuffer_projection COMMAND gbuffer_test)
    add_test(NAME oil_attributes COMMAND gbuffer_test --oil)
    add_test(NAME gbuffer_display COMMAND app --scene S5 --view validity
      --light-frame 2 --cut-frame 4 --frames 8 "${CMAKE_CURRENT_SOURCE_DIR}/assets/model.obj")
    add_test(NAME compute_copy COMMAND app --scene S1 --view copy --frames 5
      "${CMAKE_CURRENT_SOURCE_DIR}/assets/model.obj")
    add_test(NAME oil_display COMMAND app --scene S1 --method B0 --frames 5
      "${CMAKE_CURRENT_SOURCE_DIR}/assets/model.obj")
    set(gpu_tests gbuffer_projection gbuffer_display compute_copy oil_attributes oil_display)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if (Python3_Interpreter_FOUND)
      add_test(NAME oil_recording COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/RecordingTest.py" "$<TARGET_FILE:app>"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/model.obj")
      list(APPEND gpu_tests oil_recording)
    endif()
    set_tests_properties(${gpu_tests}
      PROPERTIES LABELS gpu TIMEOUT 60
      FAIL_REGULAR_EXPRESSION "Validation Error|SYNC-HAZARD|VUID-|VULKAN .error."
      ENVIRONMENT "VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT")
  endif()

  add_executable(frame_test tests/FrameTest.cc)
  target_link_libraries(frame_test PRIVATE renderer_core)
  add_test(NAME submitted_scene COMMAND frame_test)

  add_executable(sequence_test tests/SequenceTest.cc)
  target_link_libraries(sequence_test PRIVATE renderer_core)
  add_test(NAME scene_replay COMMAND sequence_test)

  add_executable(timestamps_test tests/TimestampsTest.cc)
  target_link_libraries(timestamps_test PRIVATE renderer_core)
  add_test(NAME timestamp_conversion COMMAND timestamps_test)

  add_executable(options_test tests/OptionsTest.cc)
  target_include_directories(options_test PRIVATE src)
  target_link_libraries(options_test PRIVATE glm::glm)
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
