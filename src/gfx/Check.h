#pragma once

#include <vulkan/vulkan.h>

#include <stdexcept>
#include <string>

namespace gfx {

inline void check_result(VkResult result, char const* operation) {
  if (result != VK_SUCCESS) {
    throw std::runtime_error(std::string(operation) + " failed (" + std::to_string(result) + ")");
  }
}

} // namespace gfx
