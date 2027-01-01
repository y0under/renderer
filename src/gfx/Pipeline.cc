#include "gfx/Pipeline.h"

#include "gfx/Context.h"
#include "gfx/Mesh.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace gfx {

namespace {

[[noreturn]] void fail(std::string const& msg) { throw std::runtime_error(msg); }

void vk_check(VkResult r, char const* what) {
  if (r != VK_SUCCESS) {
    fail(std::string("Vulkan error: ") + what + " (" + std::to_string(static_cast<int>(r)) + ")");
  }
}

std::vector<std::uint32_t> read_spirv(std::string const& path) {
  std::ifstream ifs(path, std::ios::binary | std::ios::ate);
  if (!ifs) {
    fail(std::string("Failed to open SPIR-V file: ") + path);
  }

  std::streamsize const size = ifs.tellg();
  if (size <= 0) {
    fail(std::string("SPIR-V file is empty: ") + path);
  }
  if ((size % 4) != 0) {
    fail(std::string("SPIR-V file size is not multiple of 4: ") + path);
  }

  std::vector<std::uint32_t> data(static_cast<std::size_t>(size / 4));
  ifs.seekg(0, std::ios::beg);
  if (!ifs.read(reinterpret_cast<char*>(data.data()), size)) {
    fail(std::string("Failed to read SPIR-V file: ") + path);
  }
  return data;
}

struct ShaderModule {
  VkDevice device;
  VkShaderModule handle;
  ~ShaderModule() { vkDestroyShaderModule(device, handle, nullptr); }
};

} // namespace

Pipeline::~Pipeline() {
}

Pipeline::Pipeline(Pipeline&& other) noexcept {
  *this = std::move(other);
}

Pipeline& Pipeline::operator=(Pipeline&& other) noexcept {
  if (this == &other) {
    return *this;
  }

  render_pass_ = other.render_pass_;
  pipeline_layout_ = other.pipeline_layout_;
  pipeline_ = other.pipeline_;

  other.render_pass_ = VK_NULL_HANDLE;
  other.pipeline_layout_ = VK_NULL_HANDLE;
  other.pipeline_ = VK_NULL_HANDLE;

  return *this;
}

VkFramebuffer Pipeline::create_framebuffer(Context const& ctx, VkExtent2D extent,
                                           std::span<VkImageView const> views) const {
  VkFramebufferCreateInfo ci{};
  ci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
  ci.renderPass = render_pass_;
  ci.attachmentCount = static_cast<uint32_t>(views.size());
  ci.pAttachments = views.data();
  ci.width = extent.width;
  ci.height = extent.height;
  ci.layers = 1;
  VkFramebuffer fb{};
  vk_check(vkCreateFramebuffer(ctx.device(), &ci, nullptr, &fb), "vkCreateFramebuffer");
  return fb;
}

void Pipeline::init(Context const& ctx, Pass pass, std::span<VkFormat const> colors,
                    VkFormat depth, VkDescriptorSetLayout descriptors) {
  bool const offscreen = pass == Pass::geometry;
  bool const fullscreen = pass == Pass::display;
  bool const has_depth = depth != VK_FORMAT_UNDEFINED;
  auto const color_count = static_cast<uint32_t>(colors.size());
  if (color_count != (offscreen ? 4u : 1u) || has_depth == fullscreen) {
    fail("Unexpected attachment configuration for graphics pass");
  }

  std::vector<VkAttachmentDescription> attachments(color_count + has_depth);
  std::vector<VkAttachmentReference> color_refs(color_count);
  for (auto& attachment : attachments) {
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  }
  for (uint32_t i = 0; i < color_count; ++i) {
    attachments[i].format = colors[i];
    attachments[i].finalLayout = offscreen ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                           : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    color_refs[i] = {i, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
  }
  VkAttachmentReference depth_ref{color_count, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
  if (has_depth) {
    auto& attachment = attachments.back();
    attachment.format = depth;
    attachment.storeOp = offscreen ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.finalLayout = offscreen ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                                       : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  }

  VkSubpassDescription subpass{};
  subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
  subpass.colorAttachmentCount = color_count;
  subpass.pColorAttachments = color_refs.data();
  subpass.pDepthStencilAttachment = has_depth ? &depth_ref : nullptr;

  // Preview shares depth between submissions. Offscreen attachments belong to a
  // fenced slot and must be visible to texture reads in the display pass.
  VkPipelineStageFlags const writes = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
      VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
  VkSubpassDependency deps[2]{};
  deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
  deps[0].dstSubpass = 0;
  deps[0].srcStageMask = writes;
  deps[0].dstStageMask = writes;
  deps[0].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  deps[1].srcSubpass = 0;
  deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
  deps[1].srcStageMask = writes;
  deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

  VkRenderPassCreateInfo rpci{};
  rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
  rpci.attachmentCount = static_cast<uint32_t>(attachments.size());
  rpci.pAttachments = attachments.data();
  rpci.subpassCount = 1;
  rpci.pSubpasses = &subpass;
  rpci.dependencyCount = offscreen ? 2 : 1;
  rpci.pDependencies = deps;
  vk_check(vkCreateRenderPass(ctx.device(), &rpci, nullptr, &render_pass_), "vkCreateRenderPass");

  auto const name = fullscreen ? "display" : (offscreen ? "geometry" : "mesh");
  auto const base = std::string(GFX_SHADER_DIR) + "/" + name;
  ShaderModule vert{ctx.device(), create_shader_module(ctx, base + ".vert.spv")};
  ShaderModule frag{ctx.device(), create_shader_module(ctx, base + ".frag.spv")};

  VkPipelineShaderStageCreateInfo stages[2]{};
  stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = vert.handle;
  stages[0].pName = "main";

  stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = frag.handle;
  stages[1].pName = "main";

  VkBool32 const manual_srgb = colors[0] == VK_FORMAT_R8G8B8A8_UNORM || colors[0] == VK_FORMAT_B8G8R8A8_UNORM;
  VkSpecializationMapEntry const entry{0, 0, sizeof(manual_srgb)};
  VkSpecializationInfo const output{1, &entry, sizeof(manual_srgb), &manual_srgb};
  if (!offscreen) stages[1].pSpecializationInfo = &output;

  // ---- Vertex input (pos, normal, uv) ----
  VkVertexInputBindingDescription binding = Vertex::binding_description();
  VkVertexInputAttributeDescription attrs[3]{};
  Vertex::attribute_descriptions(attrs);

  VkPipelineVertexInputStateCreateInfo vi{};
  vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
  vi.vertexBindingDescriptionCount = fullscreen ? 0 : 1;
  vi.pVertexBindingDescriptions = &binding;
  vi.vertexAttributeDescriptionCount = fullscreen ? 0 : 3;
  vi.pVertexAttributeDescriptions = attrs;

  VkPipelineInputAssemblyStateCreateInfo ia{};
  ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  ia.primitiveRestartEnable = VK_FALSE;

  VkPipelineViewportStateCreateInfo vp{};
  vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
  vp.viewportCount = 1;
  vp.scissorCount = 1;

  VkPipelineRasterizationStateCreateInfo rs{};
  rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
  rs.depthClampEnable = VK_FALSE;
  rs.rasterizerDiscardEnable = VK_FALSE;
  rs.polygonMode = VK_POLYGON_MODE_FILL;
  rs.cullMode = fullscreen ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
  rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  rs.depthBiasEnable = VK_FALSE;
  rs.lineWidth = 1.0f;

  VkPipelineMultisampleStateCreateInfo ms{};
  ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
  ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

  VkPipelineDepthStencilStateCreateInfo ds_depth{};
  ds_depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
  ds_depth.depthTestEnable = has_depth;
  ds_depth.depthWriteEnable = has_depth;
  ds_depth.depthCompareOp = VK_COMPARE_OP_LESS;
  ds_depth.depthBoundsTestEnable = VK_FALSE;
  ds_depth.stencilTestEnable = VK_FALSE;

  VkPipelineColorBlendAttachmentState cb_att{};
  cb_att.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT
    | VK_COLOR_COMPONENT_G_BIT
    | VK_COLOR_COMPONENT_B_BIT
    | VK_COLOR_COMPONENT_A_BIT;
  cb_att.blendEnable = VK_FALSE;

  std::vector<VkPipelineColorBlendAttachmentState> blend(color_count, cb_att);
  VkPipelineColorBlendStateCreateInfo cb{};
  cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
  cb.attachmentCount = color_count;
  cb.pAttachments = blend.data();

  VkDynamicState dynamics[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};

  VkPipelineDynamicStateCreateInfo ds{};
  ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
  ds.dynamicStateCount = static_cast<uint32_t>(sizeof(dynamics) / sizeof(dynamics[0]));
  ds.pDynamicStates = dynamics;

  VkPushConstantRange pcr{};
  pcr.stageFlags = fullscreen ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
  pcr.size = pass == Pass::preview ? 64u : sizeof(uint32_t);

  VkPipelineLayoutCreateInfo plci{};
  plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  if (descriptors != VK_NULL_HANDLE) {
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &descriptors;
  }
  plci.pushConstantRangeCount = 1;
  plci.pPushConstantRanges = &pcr;

  vk_check(vkCreatePipelineLayout(ctx.device(), &plci, nullptr, &pipeline_layout_), "vkCreatePipelineLayout");

  VkGraphicsPipelineCreateInfo gpci{};
  gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
  gpci.stageCount = 2;
  gpci.pStages = stages;
  gpci.pVertexInputState = &vi;
  gpci.pInputAssemblyState = &ia;
  gpci.pViewportState = &vp;
  gpci.pRasterizationState = &rs;
  gpci.pMultisampleState = &ms;
  gpci.pDepthStencilState = &ds_depth;
  gpci.pColorBlendState = &cb;
  gpci.pDynamicState = &ds;
  gpci.layout = pipeline_layout_;
  gpci.renderPass = render_pass_;
  gpci.subpass = 0;

  vk_check(vkCreateGraphicsPipelines(ctx.device(), VK_NULL_HANDLE, 1, &gpci, nullptr, &pipeline_),
           "vkCreateGraphicsPipelines");
}

void Pipeline::begin(VkCommandBuffer cb, VkFramebuffer fb, VkExtent2D extent,
                     std::span<VkClearValue const> clears) const {
  VkRenderPassBeginInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  info.renderPass = render_pass_;
  info.framebuffer = fb;
  info.renderArea.extent = extent;
  info.clearValueCount = static_cast<uint32_t>(clears.size());
  info.pClearValues = clears.data();
  vkCmdBeginRenderPass(cb, &info, VK_SUBPASS_CONTENTS_INLINE);
  vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
  VkViewport const viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
  VkRect2D const scissor{{0, 0}, extent};
  vkCmdSetViewport(cb, 0, 1, &viewport);
  vkCmdSetScissor(cb, 0, 1, &scissor);
}

void Pipeline::shutdown(Context const& ctx) {
  if (pipeline_ != VK_NULL_HANDLE) {
    vkDestroyPipeline(ctx.device(), pipeline_, nullptr);
    pipeline_ = VK_NULL_HANDLE;
  }
  if (pipeline_layout_ != VK_NULL_HANDLE) {
    vkDestroyPipelineLayout(ctx.device(), pipeline_layout_, nullptr);
    pipeline_layout_ = VK_NULL_HANDLE;
  }
  if (render_pass_ != VK_NULL_HANDLE) {
    vkDestroyRenderPass(ctx.device(), render_pass_, nullptr);
    render_pass_ = VK_NULL_HANDLE;
  }
}

VkShaderModule Pipeline::create_shader_module(Context const& ctx, std::string const& path) {
  auto const code = read_spirv(path);

  VkShaderModuleCreateInfo ci{};
  ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  ci.codeSize = code.size() * sizeof(std::uint32_t);
  ci.pCode = code.data();

  VkShaderModule m = VK_NULL_HANDLE;
  vk_check(vkCreateShaderModule(ctx.device(), &ci, nullptr, &m), "vkCreateShaderModule");
  return m;
}

} // namespace gfx
