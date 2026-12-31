#include "vk_caps.h"
#include "vk_icd_loader.hpp"

#include <cstdio>
#include <cstring>

#ifdef POCKETNT_HAVE_VULKAN
#include "vk_internal.hpp"
#include "vk_shaders.hpp"

namespace {

using namespace pocketnt::vk;

constexpr uint32_t kWidth = 256;
constexpr uint32_t kHeight = 256;

template <typename T>
T load_proc(PFN_vkGetInstanceProcAddr gipa, VkInstance instance,
            const char* name) {
  return reinterpret_cast<T>(gipa(instance, name));
}

int find_memory_type(const VkPhysicalDeviceMemoryProperties& mp,
                     uint32_t bits, VkMemoryPropertyFlags wanted) {
  for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
    if ((bits & (1u << i)) &&
        (mp.memoryTypes[i].propertyFlags & wanted) == wanted) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

int run_on_core(const Core& core, const Candidate& candidate, char* report,
                int cap) {
  auto gipa = core.gipa;
  VkInstance inst = core.instance;

  auto create_device = load_proc<PFN_vkCreateDevice>(gipa, inst, "vkCreateDevice");
  auto destroy_device = load_proc<PFN_vkDestroyDevice>(gipa, inst, "vkDestroyDevice");
  auto get_device_queue = load_proc<PFN_vkGetDeviceQueue>(gipa, inst, "vkGetDeviceQueue");
  auto get_mem_props = load_proc<PFN_vkGetPhysicalDeviceMemoryProperties>(
      gipa, inst, "vkGetPhysicalDeviceMemoryProperties");
  auto create_image = load_proc<PFN_vkCreateImage>(gipa, inst, "vkCreateImage");
  auto destroy_image = load_proc<PFN_vkDestroyImage>(gipa, inst, "vkDestroyImage");
  auto get_image_req = load_proc<PFN_vkGetImageMemoryRequirements>(
      gipa, inst, "vkGetImageMemoryRequirements");
  auto allocate_memory = load_proc<PFN_vkAllocateMemory>(gipa, inst, "vkAllocateMemory");
  auto free_memory = load_proc<PFN_vkFreeMemory>(gipa, inst, "vkFreeMemory");
  auto bind_image_memory = load_proc<PFN_vkBindImageMemory>(gipa, inst, "vkBindImageMemory");
  auto create_image_view = load_proc<PFN_vkCreateImageView>(gipa, inst, "vkCreateImageView");
  auto destroy_image_view = load_proc<PFN_vkDestroyImageView>(gipa, inst, "vkDestroyImageView");
  auto create_render_pass = load_proc<PFN_vkCreateRenderPass>(gipa, inst, "vkCreateRenderPass");
  auto destroy_render_pass = load_proc<PFN_vkDestroyRenderPass>(gipa, inst, "vkDestroyRenderPass");
  auto create_framebuffer = load_proc<PFN_vkCreateFramebuffer>(gipa, inst, "vkCreateFramebuffer");
  auto destroy_framebuffer = load_proc<PFN_vkDestroyFramebuffer>(gipa, inst, "vkDestroyFramebuffer");
  auto create_shader_module = load_proc<PFN_vkCreateShaderModule>(gipa, inst, "vkCreateShaderModule");
  auto destroy_shader_module = load_proc<PFN_vkDestroyShaderModule>(gipa, inst, "vkDestroyShaderModule");
  auto create_pipeline_layout = load_proc<PFN_vkCreatePipelineLayout>(gipa, inst, "vkCreatePipelineLayout");
  auto destroy_pipeline_layout = load_proc<PFN_vkDestroyPipelineLayout>(gipa, inst, "vkDestroyPipelineLayout");
  auto create_graphics_pipelines = load_proc<PFN_vkCreateGraphicsPipelines>(
      gipa, inst, "vkCreateGraphicsPipelines");
  auto destroy_pipeline = load_proc<PFN_vkDestroyPipeline>(gipa, inst, "vkDestroyPipeline");
  auto create_command_pool = load_proc<PFN_vkCreateCommandPool>(gipa, inst, "vkCreateCommandPool");
  auto destroy_command_pool = load_proc<PFN_vkDestroyCommandPool>(gipa, inst, "vkDestroyCommandPool");
  auto allocate_command_buffers = load_proc<PFN_vkAllocateCommandBuffers>(
      gipa, inst, "vkAllocateCommandBuffers");
  auto free_command_buffers = load_proc<PFN_vkFreeCommandBuffers>(
      gipa, inst, "vkFreeCommandBuffers");
  auto begin_command_buffer = load_proc<PFN_vkBeginCommandBuffer>(
      gipa, inst, "vkBeginCommandBuffer");
  auto end_command_buffer = load_proc<PFN_vkEndCommandBuffer>(gipa, inst, "vkEndCommandBuffer");
  auto cmd_begin_render_pass = load_proc<PFN_vkCmdBeginRenderPass>(
      gipa, inst, "vkCmdBeginRenderPass");
  auto cmd_end_render_pass = load_proc<PFN_vkCmdEndRenderPass>(
      gipa, inst, "vkCmdEndRenderPass");
  auto cmd_bind_pipeline = load_proc<PFN_vkCmdBindPipeline>(gipa, inst, "vkCmdBindPipeline");
  auto cmd_draw = load_proc<PFN_vkCmdDraw>(gipa, inst, "vkCmdDraw");
  auto cmd_copy_image_to_buffer = load_proc<PFN_vkCmdCopyImageToBuffer>(
      gipa, inst, "vkCmdCopyImageToBuffer");
  auto create_buffer = load_proc<PFN_vkCreateBuffer>(gipa, inst, "vkCreateBuffer");
  auto destroy_buffer = load_proc<PFN_vkDestroyBuffer>(gipa, inst, "vkDestroyBuffer");
  auto get_buffer_req = load_proc<PFN_vkGetBufferMemoryRequirements>(
      gipa, inst, "vkGetBufferMemoryRequirements");
  auto bind_buffer_memory = load_proc<PFN_vkBindBufferMemory>(
      gipa, inst, "vkBindBufferMemory");
  auto create_fence = load_proc<PFN_vkCreateFence>(gipa, inst, "vkCreateFence");
  auto destroy_fence = load_proc<PFN_vkDestroyFence>(gipa, inst, "vkDestroyFence");
  auto wait_for_fences = load_proc<PFN_vkWaitForFences>(gipa, inst, "vkWaitForFences");
  auto queue_submit = load_proc<PFN_vkQueueSubmit>(gipa, inst, "vkQueueSubmit");
  auto map_memory = load_proc<PFN_vkMapMemory>(gipa, inst, "vkMapMemory");
  auto unmap_memory = load_proc<PFN_vkUnmapMemory>(gipa, inst, "vkUnmapMemory");

  if (!create_device || !destroy_device || !get_device_queue || !get_mem_props ||
      !create_image || !destroy_image || !get_image_req || !allocate_memory ||
      !free_memory || !bind_image_memory || !create_image_view ||
      !destroy_image_view || !create_render_pass || !destroy_render_pass ||
      !create_framebuffer || !destroy_framebuffer || !create_shader_module ||
      !destroy_shader_module || !create_pipeline_layout ||
      !destroy_pipeline_layout || !create_graphics_pipelines ||
      !destroy_pipeline || !create_command_pool || !destroy_command_pool ||
      !allocate_command_buffers || !free_command_buffers ||
      !begin_command_buffer || !end_command_buffer || !cmd_begin_render_pass ||
      !cmd_end_render_pass || !cmd_bind_pipeline || !cmd_draw ||
      !cmd_copy_image_to_buffer || !create_buffer || !destroy_buffer ||
      !get_buffer_req || !bind_buffer_memory || !create_fence ||
      !destroy_fence || !wait_for_fences || !queue_submit || !map_memory ||
      !unmap_memory) {
    std::snprintf(report, cap, "FAIL missing Vulkan entry points");
    return -1;
  }

  VkDevice device = VK_NULL_HANDLE;
  VkQueue queue = VK_NULL_HANDLE;
  VkPhysicalDeviceMemoryProperties mem_props{};
  VkImage image = VK_NULL_HANDLE;
  VkDeviceMemory image_mem = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  VkRenderPass render_pass = VK_NULL_HANDLE;
  VkFramebuffer framebuffer = VK_NULL_HANDLE;
  VkShaderModule vert = VK_NULL_HANDLE;
  VkShaderModule frag = VK_NULL_HANDLE;
  VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory buffer_mem = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
  bool freed_buffer_mem = false;
  bool freed_image_mem = false;
  const VkDeviceSize buffer_size =
      static_cast<VkDeviceSize>(kWidth) * kHeight * 4;
  int result = -1;

#define VK_TRY(expr)                                                           \
  do {                                                                         \
    VkResult r_ = (expr);                                                      \
    if (r_ != VK_SUCCESS) {                                                    \
      std::snprintf(report, cap, "FAIL %s (VkResult %d)", #expr, (int)r_);     \
      goto cleanup;                                                            \
    }                                                                          \
  } while (0)

  {
    float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = core.queue_family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;
    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    VK_TRY(create_device(core.phys, &dci, nullptr, &device));
    get_device_queue(device, core.queue_family, 0, &queue);
    get_mem_props(core.phys, &mem_props);
  }

  {
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_R8G8B8A8_UNORM;
    ici.extent = {kWidth, kHeight, 1};
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_TRY(create_image(device, &ici, nullptr, &image));

    VkMemoryRequirements req{};
    get_image_req(device, image, &req);
    int type = find_memory_type(mem_props, req.memoryTypeBits,
                                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (type < 0) {
      std::snprintf(report, cap, "FAIL no device-local memory type");
      goto cleanup;
    }
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = static_cast<uint32_t>(type);
    VK_TRY(allocate_memory(device, &mai, nullptr, &image_mem));
    freed_image_mem = true;
    VK_TRY(bind_image_memory(device, image, image_mem, 0));

    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = image;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = VK_FORMAT_R8G8B8A8_UNORM;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.levelCount = 1;
    ivci.subresourceRange.layerCount = 1;
    VK_TRY(create_image_view(device, &ivci, nullptr, &view));
  }

  {
    VkAttachmentDescription att{};
    att.format = VK_FORMAT_R8G8B8A8_UNORM;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentReference ref{};
    ref.attachment = 0;
    ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;
    VkSubpassDependency dep{};
    dep.srcSubpass = 0;
    dep.dstSubpass = VK_SUBPASS_EXTERNAL;
    dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dep.dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
    dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dep.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    VkRenderPassCreateInfo rpci{};
    rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpci.attachmentCount = 1;
    rpci.pAttachments = &att;
    rpci.subpassCount = 1;
    rpci.pSubpasses = &sub;
    rpci.dependencyCount = 1;
    rpci.pDependencies = &dep;
    VK_TRY(create_render_pass(device, &rpci, nullptr, &render_pass));

    VkFramebufferCreateInfo fbci{};
    fbci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbci.renderPass = render_pass;
    fbci.attachmentCount = 1;
    fbci.pAttachments = &view;
    fbci.width = kWidth;
    fbci.height = kHeight;
    fbci.layers = 1;
    VK_TRY(create_framebuffer(device, &fbci, nullptr, &framebuffer));
  }

  {
    VkShaderModuleCreateInfo vsci{};
    vsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    vsci.codeSize = sizeof(shaders::kTriangleVert);
    vsci.pCode = shaders::kTriangleVert;
    VK_TRY(create_shader_module(device, &vsci, nullptr, &vert));
    VkShaderModuleCreateInfo fsci{};
    fsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    fsci.codeSize = sizeof(shaders::kTriangleFrag);
    fsci.pCode = shaders::kTriangleFrag;
    VK_TRY(create_shader_module(device, &fsci, nullptr, &frag));
  }

  {
    VkPipelineLayoutCreateInfo plci{};
    plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    VK_TRY(create_pipeline_layout(device, &plci, nullptr, &pipeline_layout));

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkViewport vp{};
    vp.width = static_cast<float>(kWidth);
    vp.height = static_cast<float>(kHeight);
    vp.maxDepth = 1.0f;
    VkRect2D sc{};
    sc.extent = {kWidth, kHeight};
    VkPipelineViewportStateCreateInfo vps{};
    vps.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vps.viewportCount = 1;
    vps.pViewports = &vp;
    vps.scissorCount = 1;
    vps.pScissors = &sc;

    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState cba{};
    cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                         VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1;
    cb.pAttachments = &cba;

    VkGraphicsPipelineCreateInfo gp{};
    gp.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gp.stageCount = 2;
    gp.pStages = stages;
    gp.pVertexInputState = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vps;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pColorBlendState = &cb;
    gp.layout = pipeline_layout;
    gp.renderPass = render_pass;
    gp.subpass = 0;
    VK_TRY(create_graphics_pipelines(device, VK_NULL_HANDLE, 1, &gp, nullptr, &pipeline));
  }

  {
    VkCommandPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = core.queue_family;
    VK_TRY(create_command_pool(device, &pci, nullptr, &pool));

    VkCommandBufferAllocateInfo cbai{};
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = pool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    VK_TRY(allocate_command_buffers(device, &cbai, &cmd));
  }

  {
    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = buffer_size;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VK_TRY(create_buffer(device, &bci, nullptr, &buffer));

    VkMemoryRequirements req{};
    get_buffer_req(device, buffer, &req);
    int type = find_memory_type(mem_props, req.memoryTypeBits,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (type < 0) {
      std::snprintf(report, cap, "FAIL no host-visible memory type");
      goto cleanup;
    }
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = static_cast<uint32_t>(type);
    VK_TRY(allocate_memory(device, &mai, nullptr, &buffer_mem));
    freed_buffer_mem = true;
    VK_TRY(bind_buffer_memory(device, buffer, buffer_mem, 0));
  }

  {
    VkFenceCreateInfo fci{};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VK_TRY(create_fence(device, &fci, nullptr, &fence));

    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(begin_command_buffer(cmd, &bi));

    VkClearValue clear{};
    clear.color.float32[0] = 0.03f;
    clear.color.float32[1] = 0.06f;
    clear.color.float32[2] = 0.10f;
    clear.color.float32[3] = 1.0f;
    VkRenderPassBeginInfo rbi{};
    rbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rbi.renderPass = render_pass;
    rbi.framebuffer = framebuffer;
    rbi.renderArea.extent = {kWidth, kHeight};
    rbi.clearValueCount = 1;
    rbi.pClearValues = &clear;
    cmd_begin_render_pass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
    cmd_bind_pipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    cmd_draw(cmd, 3, 1, 0, 0);
    cmd_end_render_pass(cmd);

    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = {kWidth, kHeight, 1};
    cmd_copy_image_to_buffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             buffer, 1, &region);
    VK_TRY(end_command_buffer(cmd));

    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    VK_TRY(queue_submit(queue, 1, &si, fence));
    VkResult wait = wait_for_fences(device, 1, &fence, VK_TRUE, 5000000000ull);
    if (wait != VK_SUCCESS) {
      std::snprintf(report, cap, "FAIL vkWaitForFences (VkResult %d)", (int)wait);
      goto cleanup;
    }
  }

  {
    void* mapped = nullptr;
    VK_TRY(map_memory(device, buffer_mem, 0, buffer_size, 0, &mapped));
    if (!mapped) {
      std::snprintf(report, cap, "FAIL mapped pointer is null");
      goto cleanup;
    }
    const auto* px = static_cast<const unsigned char*>(mapped);
    uint32_t colored = 0;
    for (uint32_t i = 0; i < kWidth * kHeight; ++i) {
      const unsigned char r = px[i * 4 + 0];
      const unsigned char g = px[i * 4 + 1];
      const unsigned char b = px[i * 4 + 2];
      if (r > 48 || g > 48 || b > 64) colored++;
    }
    unmap_memory(device, buffer_mem);
    std::snprintf(report, cap, "%s %s %ux%u colored=%u",
                  colored > 2000 ? "PASS" : "FAIL", candidate.provider,
                  kWidth, kHeight, colored);
    result = colored > 2000 ? 0 : -1;
  }

cleanup:
#undef VK_TRY
  if (device != VK_NULL_HANDLE) {
    if (fence != VK_NULL_HANDLE) destroy_fence(device, fence, nullptr);
    if (buffer != VK_NULL_HANDLE) destroy_buffer(device, buffer, nullptr);
    if (buffer_mem != VK_NULL_HANDLE && freed_buffer_mem) free_memory(device, buffer_mem, nullptr);
    if (pool != VK_NULL_HANDLE) {
      if (cmd != VK_NULL_HANDLE) free_command_buffers(device, pool, 1, &cmd);
      destroy_command_pool(device, pool, nullptr);
    }
    if (pipeline != VK_NULL_HANDLE) destroy_pipeline(device, pipeline, nullptr);
    if (pipeline_layout != VK_NULL_HANDLE) destroy_pipeline_layout(device, pipeline_layout, nullptr);
    if (frag != VK_NULL_HANDLE) destroy_shader_module(device, frag, nullptr);
    if (vert != VK_NULL_HANDLE) destroy_shader_module(device, vert, nullptr);
    if (framebuffer != VK_NULL_HANDLE) destroy_framebuffer(device, framebuffer, nullptr);
    if (render_pass != VK_NULL_HANDLE) destroy_render_pass(device, render_pass, nullptr);
    if (view != VK_NULL_HANDLE) destroy_image_view(device, view, nullptr);
    if (image != VK_NULL_HANDLE) destroy_image(device, image, nullptr);
    if (image_mem != VK_NULL_HANDLE && freed_image_mem) free_memory(device, image_mem, nullptr);
    destroy_device(device, nullptr);
  }
  return result;
}

}  // namespace

#endif  // POCKETNT_HAVE_VULKAN

extern "C" int pocketnt_vk_triangle_run(char* report, int cap) {
  char local[256] = {};
  char* out = (report && cap > 0) ? report : local;
  int out_cap = (report && cap > 0) ? cap : static_cast<int>(sizeof(local));
  out[0] = '\0';
#ifdef POCKETNT_HAVE_VULKAN
  CandidateList list;
  discover_candidates(&list);
  int last = -1;
  for (int i = 0; i < list.count; ++i) {
    Core core;
    if (core_create(list.items[i], &core) != 0) continue;
    int rc = run_on_core(core, list.items[i], out, out_cap);
    core_destroy(&core);
    if (rc == 0) return 0;
    last = rc;
  }
  if (!out[0]) std::snprintf(out, out_cap, "SKIP no Vulkan backend");
  return last;
#else
  std::snprintf(out, out_cap, "SKIP no Vulkan in host build");
  return -1;
#endif
}
