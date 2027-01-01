#include "vk_caps.h"

#include <cstdio>
#include <cstring>

#ifdef POCKETNT_HAVE_VULKAN
#include <new>

#include "vk_internal.hpp"
#include "vk_shaders.hpp"
#ifdef __ANDROID__
#include <android/native_window.h>
#endif

namespace {
constexpr uint32_t kMaxSwapImages = 8;
constexpr uint64_t kTimeoutNs = 10000000000ull;
}  // namespace

struct PocketntVkSurface {
  pocketnt::vk::Core core;
  VkSurfaceKHR surface = VK_NULL_HANDLE;
  VkSwapchainKHR swapchain = VK_NULL_HANDLE;
  VkFormat format = VK_FORMAT_UNDEFINED;
  VkExtent2D extent{};
  VkImage images[kMaxSwapImages]{};
  VkImageView views[kMaxSwapImages]{};
  VkFramebuffer framebuffers[kMaxSwapImages]{};
  uint32_t image_count = 0;
  VkRenderPass render_pass = VK_NULL_HANDLE;
  VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkShaderModule vert = VK_NULL_HANDLE;
  VkShaderModule frag = VK_NULL_HANDLE;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkSemaphore image_available = VK_NULL_HANDLE;
  VkSemaphore render_finished = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
  bool submitted = false;
  VkQueue queue = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  uint32_t frame = 0;
  const char* present_mode = "fifo";
  char provider[24] = {};
  char device_name[96] = {};
  void* native_window = nullptr;
  PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR get_caps = nullptr;
  PFN_vkGetPhysicalDeviceSurfaceFormatsKHR get_formats = nullptr;
  PFN_vkGetPhysicalDeviceSurfacePresentModesKHR get_modes = nullptr;

  PFN_vkCreateAndroidSurfaceKHR create_android_surface = nullptr;
  PFN_vkDestroySurfaceKHR destroy_surface = nullptr;
  PFN_vkGetDeviceProcAddr get_device_proc = nullptr;
  PFN_vkCreateDevice create_device = nullptr;
  PFN_vkDestroyDevice destroy_device = nullptr;
  PFN_vkGetDeviceQueue get_device_queue = nullptr;
  PFN_vkDeviceWaitIdle device_wait_idle = nullptr;
  PFN_vkCreateSwapchainKHR create_swapchain = nullptr;
  PFN_vkDestroySwapchainKHR destroy_swapchain = nullptr;
  PFN_vkGetSwapchainImagesKHR get_swapchain_images = nullptr;
  PFN_vkAcquireNextImageKHR acquire_next_image = nullptr;
  PFN_vkQueuePresentKHR queue_present = nullptr;
  PFN_vkCreateRenderPass create_render_pass = nullptr;
  PFN_vkDestroyRenderPass destroy_render_pass = nullptr;
  PFN_vkCreateImageView create_image_view = nullptr;
  PFN_vkDestroyImageView destroy_image_view = nullptr;
  PFN_vkCreateFramebuffer create_framebuffer = nullptr;
  PFN_vkDestroyFramebuffer destroy_framebuffer = nullptr;
  PFN_vkCreateShaderModule create_shader_module = nullptr;
  PFN_vkDestroyShaderModule destroy_shader_module = nullptr;
  PFN_vkCreatePipelineLayout create_pipeline_layout = nullptr;
  PFN_vkDestroyPipelineLayout destroy_pipeline_layout = nullptr;
  PFN_vkCreateGraphicsPipelines create_graphics_pipelines = nullptr;
  PFN_vkDestroyPipeline destroy_pipeline = nullptr;
  PFN_vkCreateCommandPool create_command_pool = nullptr;
  PFN_vkDestroyCommandPool destroy_command_pool = nullptr;
  PFN_vkAllocateCommandBuffers allocate_command_buffers = nullptr;
  PFN_vkFreeCommandBuffers free_command_buffers = nullptr;
  PFN_vkBeginCommandBuffer begin_command_buffer = nullptr;
  PFN_vkEndCommandBuffer end_command_buffer = nullptr;
  PFN_vkResetCommandBuffer reset_command_buffer = nullptr;
  PFN_vkCmdBeginRenderPass cmd_begin_render_pass = nullptr;
  PFN_vkCmdEndRenderPass cmd_end_render_pass = nullptr;
  PFN_vkCmdBindPipeline cmd_bind_pipeline = nullptr;
  PFN_vkCmdDraw cmd_draw = nullptr;
  PFN_vkCreateSemaphore create_semaphore = nullptr;
  PFN_vkDestroySemaphore destroy_semaphore = nullptr;
  PFN_vkCreateFence create_fence = nullptr;
  PFN_vkDestroyFence destroy_fence = nullptr;
  PFN_vkWaitForFences wait_for_fences = nullptr;
  PFN_vkResetFences reset_fences = nullptr;
  PFN_vkQueueSubmit queue_submit = nullptr;
  PFN_vkQueueWaitIdle queue_wait_idle = nullptr;

  /* UI canvas path: CPU-rendered UI frames are uploaded to a Vulkan texture
   * and drawn fullscreen into the swapchain. The app keeps ANativeWindow owned
   * by Vulkan and never calls ANativeWindow_lock on it. */
  VkFormat ui_format = VK_FORMAT_R8G8B8A8_UNORM;
  VkImage ui_image = VK_NULL_HANDLE;
  VkDeviceMemory ui_image_mem = VK_NULL_HANDLE;
  VkImageView ui_view = VK_NULL_HANDLE;
  VkSampler ui_sampler = VK_NULL_HANDLE;
  VkDescriptorSetLayout ui_desc_layout = VK_NULL_HANDLE;
  VkDescriptorPool ui_desc_pool = VK_NULL_HANDLE;
  VkDescriptorSet ui_desc_set = VK_NULL_HANDLE;
  VkPipelineLayout ui_pipeline_layout = VK_NULL_HANDLE;
  VkPipeline ui_pipeline = VK_NULL_HANDLE;
  VkShaderModule ui_vert = VK_NULL_HANDLE;
  VkShaderModule ui_frag = VK_NULL_HANDLE;
  VkBuffer ui_staging = VK_NULL_HANDLE;
  VkDeviceMemory ui_staging_mem = VK_NULL_HANDLE;
  VkDeviceSize ui_staging_size = 0;
  uint32_t ui_tex_w = 0;
  uint32_t ui_tex_h = 0;
  VkPhysicalDeviceMemoryProperties mem_props{};
  bool ui_mem_props_loaded = false;
  bool ui_funcs_loaded = false;
  PFN_vkGetPhysicalDeviceMemoryProperties get_mem_props = nullptr;
  PFN_vkCreateImage create_image = nullptr;
  PFN_vkDestroyImage destroy_image = nullptr;
  PFN_vkGetImageMemoryRequirements get_image_memory_requirements = nullptr;
  PFN_vkAllocateMemory allocate_memory = nullptr;
  PFN_vkFreeMemory free_memory = nullptr;
  PFN_vkBindImageMemory bind_image_memory = nullptr;
  PFN_vkCreateSampler create_sampler = nullptr;
  PFN_vkDestroySampler destroy_sampler = nullptr;
  PFN_vkCreateDescriptorSetLayout create_desc_layout = nullptr;
  PFN_vkDestroyDescriptorSetLayout destroy_desc_layout = nullptr;
  PFN_vkCreateDescriptorPool create_desc_pool = nullptr;
  PFN_vkDestroyDescriptorPool destroy_desc_pool = nullptr;
  PFN_vkAllocateDescriptorSets allocate_desc_sets = nullptr;
  PFN_vkUpdateDescriptorSets update_desc_sets = nullptr;
  PFN_vkCreateBuffer create_buffer = nullptr;
  PFN_vkDestroyBuffer destroy_buffer = nullptr;
  PFN_vkGetBufferMemoryRequirements get_buffer_memory_requirements = nullptr;
  PFN_vkBindBufferMemory bind_buffer_memory = nullptr;
  PFN_vkMapMemory map_memory = nullptr;
  PFN_vkUnmapMemory unmap_memory = nullptr;
  PFN_vkCmdPipelineBarrier cmd_pipeline_barrier = nullptr;
  PFN_vkCmdCopyBufferToImage cmd_copy_buffer_to_image = nullptr;
  PFN_vkCmdBindDescriptorSets cmd_bind_descriptor_sets = nullptr;
};

namespace pocketnt::vk {
namespace {

template <typename T>
T instance_proc(PFN_vkGetInstanceProcAddr gipa, VkInstance instance,
                const char* name) {
  return reinterpret_cast<T>(gipa(instance, name));
}

template <typename T>
bool device_proc(PFN_vkGetDeviceProcAddr gdpa, VkDevice device,
                 const char* name, T* out) {
  *out = reinterpret_cast<T>(gdpa(device, name));
  return *out != nullptr;
}

void set_report(char* report, int cap, const char* text) {
  if (report && cap > 0) std::snprintf(report, cap, "%s", text);
}

int find_memory_type(const VkPhysicalDeviceMemoryProperties& mp, uint32_t bits,
                     VkMemoryPropertyFlags wanted) {
  for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
    if ((bits & (1u << i)) &&
        (mp.memoryTypes[i].propertyFlags & wanted) == wanted) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void append_reason(char* buf, size_t cap, const char* provider,
                   const char* why) {
  if (!buf || cap == 0) return;
  size_t used = std::strlen(buf);
  if (used + 1 >= cap) return;
  std::snprintf(buf + used, cap - used, "%s%s=%s", used ? "; " : "", provider,
                why && why[0] ? why : "unusable");
}

bool load_device_functions(PocketntVkSurface* s) {
  auto gdpa = s->get_device_proc;
  VkDevice d = s->device;
  bool ok = true;
  ok &= device_proc(gdpa, d, "vkDestroyDevice", &s->destroy_device);
  ok &= device_proc(gdpa, d, "vkGetDeviceQueue", &s->get_device_queue);
  ok &= device_proc(gdpa, d, "vkDeviceWaitIdle", &s->device_wait_idle);
  ok &= device_proc(gdpa, d, "vkCreateSwapchainKHR", &s->create_swapchain);
  ok &= device_proc(gdpa, d, "vkDestroySwapchainKHR", &s->destroy_swapchain);
  ok &= device_proc(gdpa, d, "vkGetSwapchainImagesKHR", &s->get_swapchain_images);
  ok &= device_proc(gdpa, d, "vkAcquireNextImageKHR", &s->acquire_next_image);
  ok &= device_proc(gdpa, d, "vkQueuePresentKHR", &s->queue_present);
  ok &= device_proc(gdpa, d, "vkCreateRenderPass", &s->create_render_pass);
  ok &= device_proc(gdpa, d, "vkDestroyRenderPass", &s->destroy_render_pass);
  ok &= device_proc(gdpa, d, "vkCreateImageView", &s->create_image_view);
  ok &= device_proc(gdpa, d, "vkDestroyImageView", &s->destroy_image_view);
  ok &= device_proc(gdpa, d, "vkCreateFramebuffer", &s->create_framebuffer);
  ok &= device_proc(gdpa, d, "vkDestroyFramebuffer", &s->destroy_framebuffer);
  ok &= device_proc(gdpa, d, "vkCreateShaderModule", &s->create_shader_module);
  ok &= device_proc(gdpa, d, "vkDestroyShaderModule", &s->destroy_shader_module);
  ok &= device_proc(gdpa, d, "vkCreatePipelineLayout", &s->create_pipeline_layout);
  ok &= device_proc(gdpa, d, "vkDestroyPipelineLayout", &s->destroy_pipeline_layout);
  ok &= device_proc(gdpa, d, "vkCreateGraphicsPipelines", &s->create_graphics_pipelines);
  ok &= device_proc(gdpa, d, "vkDestroyPipeline", &s->destroy_pipeline);
  ok &= device_proc(gdpa, d, "vkCreateCommandPool", &s->create_command_pool);
  ok &= device_proc(gdpa, d, "vkDestroyCommandPool", &s->destroy_command_pool);
  ok &= device_proc(gdpa, d, "vkAllocateCommandBuffers", &s->allocate_command_buffers);
  ok &= device_proc(gdpa, d, "vkFreeCommandBuffers", &s->free_command_buffers);
  ok &= device_proc(gdpa, d, "vkBeginCommandBuffer", &s->begin_command_buffer);
  ok &= device_proc(gdpa, d, "vkEndCommandBuffer", &s->end_command_buffer);
  ok &= device_proc(gdpa, d, "vkResetCommandBuffer", &s->reset_command_buffer);
  ok &= device_proc(gdpa, d, "vkCmdBeginRenderPass", &s->cmd_begin_render_pass);
  ok &= device_proc(gdpa, d, "vkCmdEndRenderPass", &s->cmd_end_render_pass);
  ok &= device_proc(gdpa, d, "vkCmdBindPipeline", &s->cmd_bind_pipeline);
  ok &= device_proc(gdpa, d, "vkCmdDraw", &s->cmd_draw);
  ok &= device_proc(gdpa, d, "vkCreateSemaphore", &s->create_semaphore);
  ok &= device_proc(gdpa, d, "vkDestroySemaphore", &s->destroy_semaphore);
  ok &= device_proc(gdpa, d, "vkCreateFence", &s->create_fence);
  ok &= device_proc(gdpa, d, "vkDestroyFence", &s->destroy_fence);
  ok &= device_proc(gdpa, d, "vkWaitForFences", &s->wait_for_fences);
  ok &= device_proc(gdpa, d, "vkResetFences", &s->reset_fences);
  ok &= device_proc(gdpa, d, "vkQueueSubmit", &s->queue_submit);
  ok &= device_proc(gdpa, d, "vkQueueWaitIdle", &s->queue_wait_idle);
  return ok;
}

bool choose_format(const VkSurfaceFormatKHR* formats, uint32_t count,
                   VkSurfaceFormatKHR* out) {
  static const VkFormat kPreferred[] = {
      VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM,
      VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB,
  };
  for (VkFormat wanted : kPreferred) {
    for (uint32_t i = 0; i < count; ++i) {
      if (formats[i].format == wanted) {
        *out = formats[i];
        return true;
      }
    }
  }
  if (count == 1 && formats[0].format == VK_FORMAT_UNDEFINED) {
    out->format = VK_FORMAT_B8G8R8A8_UNORM;
    out->colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    return true;
  }
  if (count > 0) {
    *out = formats[0];
    return true;
  }
  return false;
}

VkCompositeAlphaFlagBitsKHR choose_alpha(
    const VkSurfaceCapabilitiesKHR& caps) {
  static const VkCompositeAlphaFlagBitsKHR kAlpha[] = {
      VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
      VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
      VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
      VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
  };
  for (auto a : kAlpha) {
    if (caps.supportedCompositeAlpha & a) return a;
  }
  return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
}

int create_pipeline(PocketntVkSurface* s, char* why, int why_cap) {
  auto fail = [&](int rc, const char* text) {
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return rc;
  };
  auto fail_vk = [&](int rc, VkResult r, const char* what) {
    char rb[64];
    format_vk_result(rb, sizeof(rb), r);
    char text[160];
    std::snprintf(text, sizeof(text), "%s: %s", what, rb);
    return fail(rc, text);
  };
  VkShaderModuleCreateInfo vsci{};
  vsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  vsci.codeSize = sizeof(shaders::kTriangleVert);
  vsci.pCode = shaders::kTriangleVert;
  VkResult vr = s->create_shader_module(s->device, &vsci, nullptr, &s->vert);
  if (vr != VK_SUCCESS) return fail_vk(-4, vr, "vertex shader module failed");
  VkShaderModuleCreateInfo fsci{};
  fsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  fsci.codeSize = sizeof(shaders::kTriangleFrag);
  fsci.pCode = shaders::kTriangleFrag;
  VkResult fr = s->create_shader_module(s->device, &fsci, nullptr, &s->frag);
  if (fr != VK_SUCCESS) return fail_vk(-4, fr, "fragment shader module failed");

  VkPipelineLayoutCreateInfo plci{};
  plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  VkResult lr =
      s->create_pipeline_layout(s->device, &plci, nullptr, &s->pipeline_layout);
  if (lr != VK_SUCCESS) return fail_vk(-4, lr, "pipeline layout failed");

  VkPipelineShaderStageCreateInfo stages[2]{};
  stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = s->vert;
  stages[0].pName = "main";
  stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = s->frag;
  stages[1].pName = "main";

  VkPipelineVertexInputStateCreateInfo vi{};
  vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
  VkPipelineInputAssemblyStateCreateInfo ia{};
  ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

  VkViewport vp{};
  vp.width = static_cast<float>(s->extent.width);
  vp.height = static_cast<float>(s->extent.height);
  vp.maxDepth = 1.0f;
  VkRect2D sc{};
  sc.extent = s->extent;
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
  gp.layout = s->pipeline_layout;
  gp.renderPass = s->render_pass;
  gp.subpass = 0;
  VkResult pr = s->create_graphics_pipelines(s->device, VK_NULL_HANDLE, 1, &gp,
                                             nullptr, &s->pipeline);
  if (pr != VK_SUCCESS) return fail_vk(-4, pr, "graphics pipeline failed");
  return 0;
}

int create_swapchain(
    PocketntVkSurface* s, VkPhysicalDevice phys, void* native_window,
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR get_caps,
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR get_formats,
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR get_modes, char* why,
    int why_cap) {
  auto fail = [&](int rc, const char* text) {
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return rc;
  };
  auto fail_vk = [&](int rc, VkResult r, const char* what) {
    char rb[64];
    format_vk_result(rb, sizeof(rb), r);
    char text[160];
    std::snprintf(text, sizeof(text), "%s: %s", what, rb);
    return fail(rc, text);
  };
  VkSurfaceCapabilitiesKHR caps{};
  VkResult cr = get_caps(phys, s->surface, &caps);
  if (cr != VK_SUCCESS)
    return fail_vk(-4, cr, "surface capabilities failed");
  VkSurfaceFormatKHR formats[64];
  uint32_t format_count = 64;
  VkResult fr = get_formats(phys, s->surface, &format_count, formats);
  if (fr != VK_SUCCESS) return fail_vk(-4, fr, "surface formats failed");
  if (format_count == 0) return fail(-4, "no surface formats");
  if (format_count > 64) format_count = 64;
  VkPresentModeKHR modes[16];
  uint32_t mode_count = 16;
  VkResult mr = get_modes(phys, s->surface, &mode_count, modes);
  if (mr != VK_SUCCESS) return fail_vk(-4, mr, "present modes failed");
  if (mode_count == 0) return fail(-4, "no present modes");
  if (mode_count > 16) mode_count = 16;

  VkSurfaceFormatKHR chosen{};
  if (!choose_format(formats, format_count, &chosen))
    return fail(-4, "no usable surface format");
  VkPresentModeKHR present = VK_PRESENT_MODE_FIFO_KHR;
  bool has_fifo = false;
  for (uint32_t i = 0; i < mode_count; ++i) {
    if (modes[i] == VK_PRESENT_MODE_FIFO_KHR) has_fifo = true;
  }
  if (!has_fifo) present = modes[0];
  s->present_mode = present == VK_PRESENT_MODE_FIFO_KHR ? "fifo"
                    : present == VK_PRESENT_MODE_MAILBOX_KHR ? "mailbox"
                    : present == VK_PRESENT_MODE_IMMEDIATE_KHR ? "immediate"
                                                               : "other";

  VkExtent2D extent{};
  if (caps.currentExtent.width != 0xFFFFFFFFu &&
      caps.currentExtent.width > 0 && caps.currentExtent.height > 0) {
    extent = caps.currentExtent;
  } else {
    extent.width = static_cast<uint32_t>(ANativeWindow_getWidth(
        static_cast<ANativeWindow*>(native_window)));
    extent.height = static_cast<uint32_t>(ANativeWindow_getHeight(
        static_cast<ANativeWindow*>(native_window)));
    if (extent.width < caps.minImageExtent.width)
      extent.width = caps.minImageExtent.width;
    if (extent.width > caps.maxImageExtent.width)
      extent.width = caps.maxImageExtent.width;
    if (extent.height < caps.minImageExtent.height)
      extent.height = caps.minImageExtent.height;
    if (extent.height > caps.maxImageExtent.height)
      extent.height = caps.maxImageExtent.height;
  }
  if (extent.width == 0 || extent.height == 0)
    return fail(-4, "zero surface extent");

  uint32_t min_images = caps.minImageCount + 1;
  if (caps.maxImageCount > 0 && min_images > caps.maxImageCount)
    min_images = caps.maxImageCount;
  VkCompositeAlphaFlagBitsKHR alpha = choose_alpha(caps);

  VkSwapchainCreateInfoKHR sci{};
  sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
  sci.surface = s->surface;
  sci.minImageCount = min_images;
  sci.imageFormat = chosen.format;
  sci.imageColorSpace = chosen.colorSpace;
  sci.imageExtent = extent;
  sci.imageArrayLayers = 1;
  sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
  sci.preTransform = caps.currentTransform;
  sci.compositeAlpha = alpha;
  sci.presentMode = present;
  sci.clipped = VK_TRUE;
  sci.oldSwapchain = VK_NULL_HANDLE;
  VkResult sr = s->create_swapchain(s->device, &sci, nullptr, &s->swapchain);
  if (sr != VK_SUCCESS)
    return fail_vk(-4, sr, "vkCreateSwapchainKHR failed");

  uint32_t count = 0;
  VkResult gr =
      s->get_swapchain_images(s->device, s->swapchain, &count, nullptr);
  if (gr != VK_SUCCESS) return fail_vk(-4, gr, "swapchain image count failed");
  if (count == 0) return fail(-4, "no swapchain images");
  if (count > kMaxSwapImages) return fail(-4, "too many swapchain images");
  gr = s->get_swapchain_images(s->device, s->swapchain, &count, s->images);
  if (gr != VK_SUCCESS) return fail_vk(-4, gr, "swapchain images failed");
  s->image_count = count;
  s->format = chosen.format;
  s->extent = extent;

  for (uint32_t i = 0; i < s->image_count; ++i) {
    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = s->images[i];
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = s->format;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.levelCount = 1;
    ivci.subresourceRange.layerCount = 1;
    VkResult ir = s->create_image_view(s->device, &ivci, nullptr, &s->views[i]);
    if (ir != VK_SUCCESS)
      return fail_vk(-4, ir, "swapchain image view failed");
  }

  VkAttachmentDescription att{};
  att.format = s->format;
  att.samples = VK_SAMPLE_COUNT_1_BIT;
  att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
  att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
  att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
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
  dep.dstStageMask = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
  dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  dep.dstAccessMask = 0;
  VkRenderPassCreateInfo rpci{};
  rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
  rpci.attachmentCount = 1;
  rpci.pAttachments = &att;
  rpci.subpassCount = 1;
  rpci.pSubpasses = &sub;
  rpci.dependencyCount = 1;
  rpci.pDependencies = &dep;
  VkResult rr = s->create_render_pass(s->device, &rpci, nullptr, &s->render_pass);
  if (rr != VK_SUCCESS) return fail_vk(-4, rr, "swapchain render pass failed");

  int rc = create_pipeline(s, why, why_cap);
  if (rc != 0) return rc;

  for (uint32_t i = 0; i < s->image_count; ++i) {
    VkFramebufferCreateInfo fbci{};
    fbci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbci.renderPass = s->render_pass;
    fbci.attachmentCount = 1;
    fbci.pAttachments = &s->views[i];
    fbci.width = s->extent.width;
    fbci.height = s->extent.height;
    fbci.layers = 1;
    VkResult br =
        s->create_framebuffer(s->device, &fbci, nullptr, &s->framebuffers[i]);
    if (br != VK_SUCCESS)
      return fail_vk(-4, br, "swapchain framebuffer failed");
  }
  return 0;
}

void destroy_semaphores(PocketntVkSurface* s) {
  if (!s || !s->device) return;
  VkDevice d = s->device;
  if (s->image_available && s->destroy_semaphore)
    s->destroy_semaphore(d, s->image_available, nullptr);
  if (s->render_finished && s->destroy_semaphore)
    s->destroy_semaphore(d, s->render_finished, nullptr);
  s->image_available = VK_NULL_HANDLE;
  s->render_finished = VK_NULL_HANDLE;
}

int create_semaphores(PocketntVkSurface* s, char* why, int why_cap) {
  auto fail_vk = [&](int rc, VkResult r, const char* what) {
    char rb[64];
    format_vk_result(rb, sizeof(rb), r);
    char text[160];
    std::snprintf(text, sizeof(text), "%s: %s", what, rb);
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return rc;
  };
  if (!s->create_semaphore) {
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", "missing vkCreateSemaphore");
    return -3;
  }
  VkSemaphoreCreateInfo sci{};
  sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
  VkResult r1 =
      s->create_semaphore(s->device, &sci, nullptr, &s->image_available);
  if (r1 != VK_SUCCESS)
    return fail_vk(-4, r1, "vkCreateSemaphore(image available) failed");
  VkResult r2 =
      s->create_semaphore(s->device, &sci, nullptr, &s->render_finished);
  if (r2 != VK_SUCCESS)
    return fail_vk(-4, r2, "vkCreateSemaphore(render finished) failed");
  return 0;
}

bool load_ui_functions(PocketntVkSurface* s, char* why, int why_cap) {
  if (s->ui_funcs_loaded) return true;
  auto fail = [&](const char* text) {
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return false;
  };
  auto gdpa = s->get_device_proc;
  VkDevice d = s->device;
  s->get_mem_props = instance_proc<PFN_vkGetPhysicalDeviceMemoryProperties>(
      s->core.gipa, s->core.instance, "vkGetPhysicalDeviceMemoryProperties");
  if (!s->get_mem_props)
    return fail("missing vkGetPhysicalDeviceMemoryProperties");
  if (!device_proc(gdpa, d, "vkCreateImage", &s->create_image) ||
      !device_proc(gdpa, d, "vkDestroyImage", &s->destroy_image) ||
      !device_proc(gdpa, d, "vkGetImageMemoryRequirements",
                   &s->get_image_memory_requirements) ||
      !device_proc(gdpa, d, "vkAllocateMemory", &s->allocate_memory) ||
      !device_proc(gdpa, d, "vkFreeMemory", &s->free_memory) ||
      !device_proc(gdpa, d, "vkBindImageMemory", &s->bind_image_memory) ||
      !device_proc(gdpa, d, "vkCreateSampler", &s->create_sampler) ||
      !device_proc(gdpa, d, "vkDestroySampler", &s->destroy_sampler) ||
      !device_proc(gdpa, d, "vkCreateDescriptorSetLayout",
                   &s->create_desc_layout) ||
      !device_proc(gdpa, d, "vkDestroyDescriptorSetLayout",
                   &s->destroy_desc_layout) ||
      !device_proc(gdpa, d, "vkCreateDescriptorPool", &s->create_desc_pool) ||
      !device_proc(gdpa, d, "vkDestroyDescriptorPool", &s->destroy_desc_pool) ||
      !device_proc(gdpa, d, "vkAllocateDescriptorSets",
                   &s->allocate_desc_sets) ||
      !device_proc(gdpa, d, "vkUpdateDescriptorSets", &s->update_desc_sets) ||
      !device_proc(gdpa, d, "vkCreateBuffer", &s->create_buffer) ||
      !device_proc(gdpa, d, "vkDestroyBuffer", &s->destroy_buffer) ||
      !device_proc(gdpa, d, "vkGetBufferMemoryRequirements",
                   &s->get_buffer_memory_requirements) ||
      !device_proc(gdpa, d, "vkBindBufferMemory", &s->bind_buffer_memory) ||
      !device_proc(gdpa, d, "vkMapMemory", &s->map_memory) ||
      !device_proc(gdpa, d, "vkUnmapMemory", &s->unmap_memory) ||
      !device_proc(gdpa, d, "vkCmdPipelineBarrier", &s->cmd_pipeline_barrier) ||
      !device_proc(gdpa, d, "vkCmdCopyBufferToImage",
                   &s->cmd_copy_buffer_to_image) ||
      !device_proc(gdpa, d, "vkCmdBindDescriptorSets",
                   &s->cmd_bind_descriptor_sets)) {
    return fail("missing UI presentation entry points");
  }
  s->get_mem_props(s->core.phys, &s->mem_props);
  s->ui_mem_props_loaded = true;
  s->ui_funcs_loaded = true;
  return true;
}

void destroy_ui_pipeline(PocketntVkSurface* s) {
  if (!s || !s->device) return;
  VkDevice d = s->device;
  if (s->ui_pipeline && s->destroy_pipeline)
    s->destroy_pipeline(d, s->ui_pipeline, nullptr);
  if (s->ui_vert && s->destroy_shader_module)
    s->destroy_shader_module(d, s->ui_vert, nullptr);
  if (s->ui_frag && s->destroy_shader_module)
    s->destroy_shader_module(d, s->ui_frag, nullptr);
  s->ui_pipeline = VK_NULL_HANDLE;
  s->ui_vert = VK_NULL_HANDLE;
  s->ui_frag = VK_NULL_HANDLE;
}

void destroy_ui_texture(PocketntVkSurface* s) {
  if (!s || !s->device) return;
  VkDevice d = s->device;
  if (s->ui_view && s->destroy_image_view)
    s->destroy_image_view(d, s->ui_view, nullptr);
  if (s->ui_image && s->destroy_image)
    s->destroy_image(d, s->ui_image, nullptr);
  if (s->ui_image_mem && s->free_memory)
    s->free_memory(d, s->ui_image_mem, nullptr);
  if (s->ui_staging && s->destroy_buffer)
    s->destroy_buffer(d, s->ui_staging, nullptr);
  if (s->ui_staging_mem && s->free_memory)
    s->free_memory(d, s->ui_staging_mem, nullptr);
  s->ui_view = VK_NULL_HANDLE;
  s->ui_image = VK_NULL_HANDLE;
  s->ui_image_mem = VK_NULL_HANDLE;
  s->ui_staging = VK_NULL_HANDLE;
  s->ui_staging_mem = VK_NULL_HANDLE;
  s->ui_staging_size = 0;
  s->ui_tex_w = 0;
  s->ui_tex_h = 0;
}

void destroy_ui_base(PocketntVkSurface* s) {
  if (!s || !s->device) return;
  VkDevice d = s->device;
  if (s->ui_pipeline_layout && s->destroy_pipeline_layout)
    s->destroy_pipeline_layout(d, s->ui_pipeline_layout, nullptr);
  if (s->ui_desc_pool && s->destroy_desc_pool)
    s->destroy_desc_pool(d, s->ui_desc_pool, nullptr);
  if (s->ui_desc_layout && s->destroy_desc_layout)
    s->destroy_desc_layout(d, s->ui_desc_layout, nullptr);
  if (s->ui_sampler && s->destroy_sampler)
    s->destroy_sampler(d, s->ui_sampler, nullptr);
  s->ui_pipeline_layout = VK_NULL_HANDLE;
  s->ui_desc_pool = VK_NULL_HANDLE;
  s->ui_desc_set = VK_NULL_HANDLE;
  s->ui_desc_layout = VK_NULL_HANDLE;
  s->ui_sampler = VK_NULL_HANDLE;
}

void destroy_ui_resources(PocketntVkSurface* s) {
  if (!s || !s->device) return;
  destroy_ui_pipeline(s);
  destroy_ui_texture(s);
  destroy_ui_base(s);
}

bool create_ui_base(PocketntVkSurface* s, char* why, int why_cap) {
  if (s->ui_desc_layout != VK_NULL_HANDLE) return true;
  auto fail = [&](const char* text) {
    destroy_ui_base(s);
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return false;
  };
  VkSamplerCreateInfo sci{};
  sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
  sci.magFilter = VK_FILTER_NEAREST;
  sci.minFilter = VK_FILTER_NEAREST;
  sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sci.maxLod = 0.0f;
  if (s->create_sampler(s->device, &sci, nullptr, &s->ui_sampler) != VK_SUCCESS)
    return fail("vkCreateSampler failed");
  VkDescriptorSetLayoutBinding binding{};
  binding.binding = 0;
  binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  binding.descriptorCount = 1;
  binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  VkDescriptorSetLayoutCreateInfo dlci{};
  dlci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
  dlci.bindingCount = 1;
  dlci.pBindings = &binding;
  if (s->create_desc_layout(s->device, &dlci, nullptr, &s->ui_desc_layout) !=
      VK_SUCCESS)
    return fail("vkCreateDescriptorSetLayout failed");
  VkDescriptorPoolSize size{};
  size.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  size.descriptorCount = 1;
  VkDescriptorPoolCreateInfo dpci{};
  dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  dpci.maxSets = 1;
  dpci.poolSizeCount = 1;
  dpci.pPoolSizes = &size;
  if (s->create_desc_pool(s->device, &dpci, nullptr, &s->ui_desc_pool) !=
      VK_SUCCESS)
    return fail("vkCreateDescriptorPool failed");
  VkDescriptorSetAllocateInfo dsai{};
  dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
  dsai.descriptorPool = s->ui_desc_pool;
  dsai.descriptorSetCount = 1;
  dsai.pSetLayouts = &s->ui_desc_layout;
  if (s->allocate_desc_sets(s->device, &dsai, &s->ui_desc_set) != VK_SUCCESS)
    return fail("vkAllocateDescriptorSets failed");
  VkPipelineLayoutCreateInfo plci{};
  plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
  plci.setLayoutCount = 1;
  plci.pSetLayouts = &s->ui_desc_layout;
  if (s->create_pipeline_layout(s->device, &plci, nullptr,
                                &s->ui_pipeline_layout) != VK_SUCCESS)
    return fail("ui vkCreatePipelineLayout failed");
  return true;
}

bool create_ui_texture(PocketntVkSurface* s, uint32_t w, uint32_t h, char* why,
                       int why_cap) {
  destroy_ui_texture(s);
  auto fail = [&](const char* text) {
    destroy_ui_texture(s);
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return false;
  };
  VkImageCreateInfo ici{};
  ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  ici.imageType = VK_IMAGE_TYPE_2D;
  ici.format = s->ui_format;
  ici.extent = {w, h, 1};
  ici.mipLevels = 1;
  ici.arrayLayers = 1;
  ici.samples = VK_SAMPLE_COUNT_1_BIT;
  ici.tiling = VK_IMAGE_TILING_OPTIMAL;
  ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (s->create_image(s->device, &ici, nullptr, &s->ui_image) != VK_SUCCESS)
    return fail("ui vkCreateImage failed");
  VkMemoryRequirements req{};
  s->get_image_memory_requirements(s->device, s->ui_image, &req);
  int type = find_memory_type(s->mem_props, req.memoryTypeBits,
                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (type < 0)
    type = find_memory_type(s->mem_props, req.memoryTypeBits, 0);
  if (type < 0) return fail("no ui image memory type");
  VkMemoryAllocateInfo mai{};
  mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
  mai.allocationSize = req.size;
  mai.memoryTypeIndex = static_cast<uint32_t>(type);
  if (s->allocate_memory(s->device, &mai, nullptr, &s->ui_image_mem) !=
      VK_SUCCESS)
    return fail("ui vkAllocateMemory failed");
  if (s->bind_image_memory(s->device, s->ui_image, s->ui_image_mem, 0) !=
      VK_SUCCESS)
    return fail("ui vkBindImageMemory failed");
  VkImageViewCreateInfo ivci{};
  ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
  ivci.image = s->ui_image;
  ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
  ivci.format = s->ui_format;
  ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  ivci.subresourceRange.levelCount = 1;
  ivci.subresourceRange.layerCount = 1;
  if (s->create_image_view(s->device, &ivci, nullptr, &s->ui_view) !=
      VK_SUCCESS)
    return fail("ui vkCreateImageView failed");
  VkBufferCreateInfo bci{};
  bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
  bci.size = static_cast<VkDeviceSize>(w) * h * 4;
  bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (s->create_buffer(s->device, &bci, nullptr, &s->ui_staging) != VK_SUCCESS)
    return fail("ui vkCreateBuffer failed");
  VkMemoryRequirements breq{};
  s->get_buffer_memory_requirements(s->device, s->ui_staging, &breq);
  int btype = find_memory_type(
      s->mem_props, breq.memoryTypeBits,
      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  if (btype < 0) return fail("no host-visible coherent memory for ui staging");
  VkMemoryAllocateInfo bmai{};
  bmai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
  bmai.allocationSize = breq.size;
  bmai.memoryTypeIndex = static_cast<uint32_t>(btype);
  if (s->allocate_memory(s->device, &bmai, nullptr, &s->ui_staging_mem) !=
      VK_SUCCESS)
    return fail("ui staging vkAllocateMemory failed");
  if (s->bind_buffer_memory(s->device, s->ui_staging, s->ui_staging_mem, 0) !=
      VK_SUCCESS)
    return fail("ui staging vkBindBufferMemory failed");
  VkDescriptorImageInfo info{};
  info.sampler = s->ui_sampler;
  info.imageView = s->ui_view;
  info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  VkWriteDescriptorSet write{};
  write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
  write.dstSet = s->ui_desc_set;
  write.dstBinding = 0;
  write.descriptorCount = 1;
  write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  write.pImageInfo = &info;
  s->update_desc_sets(s->device, 1, &write, 0, nullptr);
  s->ui_tex_w = w;
  s->ui_tex_h = h;
  s->ui_staging_size = bci.size;
  return true;
}

bool create_ui_pipeline(PocketntVkSurface* s, char* why, int why_cap) {
  if (s->ui_pipeline != VK_NULL_HANDLE) return true;
  auto fail = [&](const char* text) {
    destroy_ui_pipeline(s);
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return false;
  };
  VkShaderModuleCreateInfo vsci{};
  vsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  vsci.codeSize = sizeof(shaders::kUiVert);
  vsci.pCode = shaders::kUiVert;
  if (s->create_shader_module(s->device, &vsci, nullptr, &s->ui_vert) !=
      VK_SUCCESS)
    return fail("ui vertex shader module failed");
  VkShaderModuleCreateInfo fsci{};
  fsci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
  fsci.codeSize = sizeof(shaders::kUiFrag);
  fsci.pCode = shaders::kUiFrag;
  if (s->create_shader_module(s->device, &fsci, nullptr, &s->ui_frag) !=
      VK_SUCCESS)
    return fail("ui fragment shader module failed");
  VkPipelineShaderStageCreateInfo stages[2]{};
  stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = s->ui_vert;
  stages[0].pName = "main";
  stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = s->ui_frag;
  stages[1].pName = "main";
  VkPipelineVertexInputStateCreateInfo vi{};
  vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
  VkPipelineInputAssemblyStateCreateInfo ia{};
  ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
  ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkViewport vp{};
  vp.width = static_cast<float>(s->extent.width);
  vp.height = static_cast<float>(s->extent.height);
  vp.maxDepth = 1.0f;
  VkRect2D sc{};
  sc.extent = s->extent;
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
  gp.layout = s->ui_pipeline_layout;
  gp.renderPass = s->render_pass;
  gp.subpass = 0;
  if (s->create_graphics_pipelines(s->device, VK_NULL_HANDLE, 1, &gp, nullptr,
                                   &s->ui_pipeline) != VK_SUCCESS)
    return fail("ui graphics pipeline failed");
  return true;
}

bool ensure_ui_ready(PocketntVkSurface* s, uint32_t w, uint32_t h, char* why,
                     int why_cap) {
  if (!s || !s->device) return false;
  if (!load_ui_functions(s, why, why_cap)) return false;
  if (!create_ui_base(s, why, why_cap)) return false;
  if (s->ui_view == VK_NULL_HANDLE || s->ui_tex_w != w || s->ui_tex_h != h) {
    if (!create_ui_texture(s, w, h, why, why_cap)) return false;
  }
  return create_ui_pipeline(s, why, why_cap);
}

/* Destroys every object derived from the swapchain. The device, surface,
 * command pool, and fence stay alive so the swapchain can be recreated. */
void destroy_swapchain_objects(PocketntVkSurface* s) {
  if (!s || !s->device) return;
  VkDevice d = s->device;
  for (uint32_t i = 0; i < kMaxSwapImages; ++i) {
    if (s->framebuffers[i] && s->destroy_framebuffer)
      s->destroy_framebuffer(d, s->framebuffers[i], nullptr);
    if (s->views[i] && s->destroy_image_view)
      s->destroy_image_view(d, s->views[i], nullptr);
    s->framebuffers[i] = VK_NULL_HANDLE;
    s->views[i] = VK_NULL_HANDLE;
    s->images[i] = VK_NULL_HANDLE;
  }
  if (s->pipeline && s->destroy_pipeline)
    s->destroy_pipeline(d, s->pipeline, nullptr);
  destroy_ui_pipeline(s);
  if (s->render_pass && s->destroy_render_pass)
    s->destroy_render_pass(d, s->render_pass, nullptr);
  if (s->pipeline_layout && s->destroy_pipeline_layout)
    s->destroy_pipeline_layout(d, s->pipeline_layout, nullptr);
  if (s->vert && s->destroy_shader_module)
    s->destroy_shader_module(d, s->vert, nullptr);
  if (s->frag && s->destroy_shader_module)
    s->destroy_shader_module(d, s->frag, nullptr);
  if (s->swapchain && s->destroy_swapchain)
    s->destroy_swapchain(d, s->swapchain, nullptr);
  s->pipeline = VK_NULL_HANDLE;
  s->render_pass = VK_NULL_HANDLE;
  s->pipeline_layout = VK_NULL_HANDLE;
  s->vert = VK_NULL_HANDLE;
  s->frag = VK_NULL_HANDLE;
  s->swapchain = VK_NULL_HANDLE;
  s->image_count = 0;
  s->format = VK_FORMAT_UNDEFINED;
  s->extent = VkExtent2D{};
}

int recreate_swapchain(PocketntVkSurface* s, char* why, int why_cap) {
  if (!s) return -1;
  if (s->device && s->device_wait_idle) s->device_wait_idle(s->device);
  destroy_swapchain_objects(s);
  destroy_semaphores(s);
  s->submitted = false;
  int rc = create_semaphores(s, why, why_cap);
  if (rc != 0) return rc;
  rc = create_swapchain(s, s->core.phys, s->native_window, s->get_caps,
                        s->get_formats, s->get_modes, why, why_cap);
  if (rc != 0) {
    destroy_swapchain_objects(s);
    destroy_semaphores(s);
  }
  return rc;
}

void destroy_state(PocketntVkSurface* s) {
  if (!s) return;
  VkDevice d = s->device;
  if (d && s->device_wait_idle) s->device_wait_idle(d);
  if (d) {
    if (s->fence && s->destroy_fence) s->destroy_fence(d, s->fence, nullptr);
    destroy_semaphores(s);
    if (s->cmd && s->pool && s->free_command_buffers)
      s->free_command_buffers(d, s->pool, 1, &s->cmd);
    if (s->pool && s->destroy_command_pool)
      s->destroy_command_pool(d, s->pool, nullptr);
    destroy_swapchain_objects(s);
    destroy_ui_resources(s);
    if (s->destroy_device) s->destroy_device(d, nullptr);
  }
  if (s->surface && s->destroy_surface)
    s->destroy_surface(s->core.instance, s->surface, nullptr);
  core_destroy(&s->core);
  delete s;
}

int init_state(PocketntVkSurface* s, const Candidate& candidate,
               void* native_window, char* why, int why_cap) {
  auto fail = [&](int rc, const char* text) {
    if (why && why_cap > 0) std::snprintf(why, why_cap, "%s", text);
    return rc;
  };
  auto fail_vk = [&](int rc, VkResult r, const char* what) {
    char rb[64];
    format_vk_result(rb, sizeof(rb), r);
    char text[160];
    std::snprintf(text, sizeof(text), "%s: %s", what, rb);
    return fail(rc, text);
  };
  s->native_window = native_window;
  int rc = core_open_loader(candidate, &s->core, why, why_cap);
  if (rc != 0) return rc;
  static const char* const kInstanceExts[] = {
      VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
  rc = core_create_instance(&s->core, kInstanceExts, 2, why, why_cap);
  if (rc != 0) return rc;
  VkInstance inst = s->core.instance;
  auto gipa = s->core.gipa;
  s->create_android_surface =
      instance_proc<PFN_vkCreateAndroidSurfaceKHR>(gipa, inst,
                                                   "vkCreateAndroidSurfaceKHR");
  s->destroy_surface =
      instance_proc<PFN_vkDestroySurfaceKHR>(gipa, inst, "vkDestroySurfaceKHR");
  if (!s->create_android_surface || !s->destroy_surface)
    return fail(-3, "android surface entry points missing");
  VkAndroidSurfaceCreateInfoKHR aci{};
  aci.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
  aci.window = static_cast<ANativeWindow*>(native_window);
  VkResult sr = s->create_android_surface(inst, &aci, nullptr, &s->surface);
  if (sr != VK_SUCCESS) return fail_vk(-4, sr, "vkCreateAndroidSurfaceKHR failed");
  if (s->surface == VK_NULL_HANDLE)
    return fail(-4, "vkCreateAndroidSurfaceKHR returned no surface");
  rc = core_select_device(&s->core, s->surface, why, why_cap);
  if (rc != 0) return rc;

  s->create_device = instance_proc<PFN_vkCreateDevice>(gipa, inst, "vkCreateDevice");
  s->get_device_proc =
      instance_proc<PFN_vkGetDeviceProcAddr>(gipa, inst, "vkGetDeviceProcAddr");
  if (!s->create_device || !s->get_device_proc)
    return fail(-3, "missing device entry points");
  auto get_caps = instance_proc<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>(
      gipa, inst, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
  auto get_formats = instance_proc<PFN_vkGetPhysicalDeviceSurfaceFormatsKHR>(
      gipa, inst, "vkGetPhysicalDeviceSurfaceFormatsKHR");
  auto get_modes = instance_proc<PFN_vkGetPhysicalDeviceSurfacePresentModesKHR>(
      gipa, inst, "vkGetPhysicalDeviceSurfacePresentModesKHR");
  auto enum_dev_ext = instance_proc<PFN_vkEnumerateDeviceExtensionProperties>(
      gipa, inst, "vkEnumerateDeviceExtensionProperties");
  if (!get_caps || !get_formats || !get_modes || !enum_dev_ext)
    return fail(-3, "missing surface entry points");
  s->get_caps = get_caps;
  s->get_formats = get_formats;
  s->get_modes = get_modes;

  bool has_swapchain = false;
  uint32_t ext_count = 0;
  if (enum_dev_ext(s->core.phys, nullptr, &ext_count, nullptr) == VK_SUCCESS &&
      ext_count) {
    VkExtensionProperties exts[128];
    uint32_t take = ext_count < 128 ? ext_count : 128;
    if (enum_dev_ext(s->core.phys, nullptr, &take, exts) == VK_SUCCESS) {
      for (uint32_t i = 0; i < take; ++i) {
        if (std::strcmp(exts[i].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) ==
            0)
          has_swapchain = true;
      }
    }
  }
  if (!has_swapchain) return fail(-4, "VK_KHR_swapchain not supported");

  float priority = 1.0f;
  VkDeviceQueueCreateInfo qci{};
  qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
  qci.queueFamilyIndex = s->core.queue_family;
  qci.queueCount = 1;
  qci.pQueuePriorities = &priority;
  const char* dev_exts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
  VkDeviceCreateInfo dci{};
  dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &qci;
  dci.enabledExtensionCount = 1;
  dci.ppEnabledExtensionNames = dev_exts;
  VkResult dr = s->create_device(s->core.phys, &dci, nullptr, &s->device);
  if (dr != VK_SUCCESS) {
    s->device = VK_NULL_HANDLE;
    return fail_vk(-4, dr, "vkCreateDevice failed");
  }
  if (s->device == VK_NULL_HANDLE)
    return fail(-4, "vkCreateDevice returned no device");
  if (!load_device_functions(s))
    return fail(-3, "missing swapchain entry points");
  s->get_device_queue(s->device, s->core.queue_family, 0, &s->queue);
  if (!s->queue) return fail(-4, "no device queue");

  VkCommandPoolCreateInfo pci{};
  pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pci.queueFamilyIndex = s->core.queue_family;
  VkResult cpr = s->create_command_pool(s->device, &pci, nullptr, &s->pool);
  if (cpr != VK_SUCCESS) return fail_vk(-4, cpr, "vkCreateCommandPool failed");
  VkCommandBufferAllocateInfo cbai{};
  cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
  cbai.commandPool = s->pool;
  cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cbai.commandBufferCount = 1;
  VkResult car = s->allocate_command_buffers(s->device, &cbai, &s->cmd);
  if (car != VK_SUCCESS)
    return fail_vk(-4, car, "vkAllocateCommandBuffers failed");
  rc = create_semaphores(s, why, why_cap);
  if (rc != 0) return rc;
  VkFenceCreateInfo fci{};
  fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
  VkResult fer = s->create_fence(s->device, &fci, nullptr, &s->fence);
  if (fer != VK_SUCCESS) return fail_vk(-4, fer, "vkCreateFence failed");

  rc = create_swapchain(s, s->core.phys, native_window, get_caps, get_formats,
                        get_modes, why, why_cap);
  if (rc != 0) return rc;
  std::snprintf(s->provider, sizeof(s->provider), "%s", candidate.provider);
  std::snprintf(s->device_name, sizeof(s->device_name), "%s",
                s->core.props.deviceName);
  return 0;
}

int render_frame(PocketntVkSurface* s, char* report, int cap) {
  auto set_fail_vk = [&](const char* what, VkResult r) {
    char rb[64];
    format_vk_result(rb, sizeof(rb), r);
    char buf[192];
    std::snprintf(buf, sizeof(buf), "FAIL %s: %s", what, rb);
    set_report(report, cap, buf);
  };
  const VkResult kOutOfDate = VK_ERROR_OUT_OF_DATE_KHR;
  const VkResult kSuboptimal = VK_SUBOPTIMAL_KHR;
  if (s->submitted) {
    VkResult wr =
        s->wait_for_fences(s->device, 1, &s->fence, VK_TRUE, kTimeoutNs);
    if (wr != VK_SUCCESS) {
      set_fail_vk("fence wait", wr);
      return -1;
    }
    s->submitted = false;
  }

  /* Rotation or another resize: rebuild before using the old swapchain when
   * the surface extent already changed. */
  VkSurfaceCapabilitiesKHR caps{};
  VkResult cr = s->get_caps(s->core.phys, s->surface, &caps);
  if (cr != VK_SUCCESS) {
    set_fail_vk("get surface capabilities", cr);
    return -1;
  }
  if (caps.currentExtent.width != 0xFFFFFFFFu &&
      caps.currentExtent.width > 0 && caps.currentExtent.height > 0 &&
      (caps.currentExtent.width != s->extent.width ||
       caps.currentExtent.height != s->extent.height)) {
    char why[96] = {};
    int rrc = recreate_swapchain(s, why, sizeof(why));
    if (rrc != 0) {
      char buf[192];
      std::snprintf(buf, sizeof(buf), "FAIL swapchain recreate on resize: %s",
                    why[0] ? why : "unknown error");
      set_report(report, cap, buf);
      return -2;
    }
  }

  uint32_t index = 0;
  VkResult acq = VK_SUCCESS;
  for (int attempt = 0; attempt < 2; ++attempt) {
    acq = s->acquire_next_image(s->device, s->swapchain, kTimeoutNs,
                                s->image_available, VK_NULL_HANDLE, &index);
    if (acq != kOutOfDate || attempt != 0) break;
    char why[96] = {};
    int rrc = recreate_swapchain(s, why, sizeof(why));
    if (rrc != 0) {
      char rb[64];
      format_vk_result(rb, sizeof(rb), acq);
      char buf[192];
      std::snprintf(buf, sizeof(buf),
                    "FAIL swapchain recreate after acquire %s: %s", rb,
                    why[0] ? why : "unknown error");
      set_report(report, cap, buf);
      return -2;
    }
  }
  if (acq == kOutOfDate) {
    char rb[64];
    format_vk_result(rb, sizeof(rb), acq);
    char buf[192];
    std::snprintf(buf, sizeof(buf),
                  "FAIL acquire image after swapchain recreate: %s", rb);
    set_report(report, cap, buf);
    return -2;
  }
  if (acq != VK_SUCCESS && acq != kSuboptimal) {
    set_fail_vk("acquire image", acq);
    return -1;
  }
  VkResult recreate_result = acq == kSuboptimal ? acq : VK_SUCCESS;

  if (index >= s->image_count || !s->framebuffers[index]) {
    set_report(report, cap, "FAIL bad swapchain image index");
    return -2;
  }
  VkResult rfr = s->reset_fences(s->device, 1, &s->fence);
  if (rfr != VK_SUCCESS) {
    set_fail_vk("reset fence", rfr);
    return -2;
  }
  VkResult rcb = s->reset_command_buffer(s->cmd, 0);
  if (rcb != VK_SUCCESS) {
    set_fail_vk("reset command buffer", rcb);
    return -2;
  }
  VkCommandBufferBeginInfo bi{};
  bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  VkResult br = s->begin_command_buffer(s->cmd, &bi);
  if (br != VK_SUCCESS) {
    set_fail_vk("begin command buffer", br);
    return -2;
  }
  VkClearValue clear{};
  clear.color.float32[0] = 0.03f;
  clear.color.float32[1] = 0.06f;
  clear.color.float32[2] = 0.10f;
  clear.color.float32[3] = 1.0f;
  VkRenderPassBeginInfo rbi{};
  rbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  rbi.renderPass = s->render_pass;
  rbi.framebuffer = s->framebuffers[index];
  rbi.renderArea.extent = s->extent;
  rbi.clearValueCount = 1;
  rbi.pClearValues = &clear;
  s->cmd_begin_render_pass(s->cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
  s->cmd_bind_pipeline(s->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, s->pipeline);
  s->cmd_draw(s->cmd, 3, 1, 0, 0);
  s->cmd_end_render_pass(s->cmd);
  VkResult er = s->end_command_buffer(s->cmd);
  if (er != VK_SUCCESS) {
    set_fail_vk("end command buffer", er);
    return -2;
  }
  VkPipelineStageFlags wait_stage =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  VkSubmitInfo si{};
  si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
  si.waitSemaphoreCount = 1;
  si.pWaitSemaphores = &s->image_available;
  si.pWaitDstStageMask = &wait_stage;
  si.commandBufferCount = 1;
  si.pCommandBuffers = &s->cmd;
  si.signalSemaphoreCount = 1;
  si.pSignalSemaphores = &s->render_finished;
  VkResult qr = s->queue_submit(s->queue, 1, &si, s->fence);
  if (qr != VK_SUCCESS) {
    set_fail_vk("queue submit", qr);
    return -2;
  }
  s->submitted = true;
  VkResult wr = s->wait_for_fences(s->device, 1, &s->fence, VK_TRUE, kTimeoutNs);
  if (wr != VK_SUCCESS) {
    set_fail_vk("render fence wait", wr);
    return -1;
  }
  VkPresentInfoKHR pi{};
  pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
  pi.waitSemaphoreCount = 1;
  pi.pWaitSemaphores = &s->render_finished;
  pi.swapchainCount = 1;
  pi.pSwapchains = &s->swapchain;
  pi.pImageIndices = &index;
  VkResult pr = s->queue_present(s->queue, &pi);
  s->queue_wait_idle(s->queue);
  if (pr != VK_SUCCESS && pr != kSuboptimal && pr != kOutOfDate) {
    set_fail_vk("present", pr);
    return -2;
  }

  if (pr == kOutOfDate || pr == kSuboptimal ||
      recreate_result != VK_SUCCESS) {
    if (pr != VK_SUCCESS) recreate_result = pr;
    char why[96] = {};
    int rrc = recreate_swapchain(s, why, sizeof(why));
    if (rrc != 0) {
      char rb[64];
      format_vk_result(rb, sizeof(rb), recreate_result);
      char buf[192];
      std::snprintf(buf, sizeof(buf),
                    "FAIL swapchain recreate after present %s: %s", rb,
                    why[0] ? why : "unknown error");
      set_report(report, cap, buf);
      return -2;
    }
  }
  s->frame++;
  if (report && cap > 0) {
    char extra[96] = {};
    if (recreate_result != VK_SUCCESS) {
      char rb[64];
      format_vk_result(rb, sizeof(rb), recreate_result);
      std::snprintf(extra, sizeof(extra), " recreated=%s", rb);
    }
    std::snprintf(report, cap,
                  "PASS provider=%s device=\"%s\" size=%ux%u format=%d "
                  "present=%s images=%u frame=%u%s",
                  s->provider, s->device_name[0] ? s->device_name : "unknown",
                  s->extent.width, s->extent.height,
                  static_cast<int>(s->format), s->present_mode, s->image_count,
                  s->frame, extra);
  }
  return 0;
}

int present_canvas(PocketntVkSurface* s, const unsigned int* pixels, int width,
                   int height, char* report, int cap) {
  auto fail = [&](int rc, const char* text) {
    set_report(report, cap, text);
    return rc;
  };
  auto fail_vk = [&](int rc, VkResult r, const char* what) {
    char rb[64];
    format_vk_result(rb, sizeof(rb), r);
    char text[160];
    std::snprintf(text, sizeof(text), "FAIL %s: %s", what, rb);
    return fail(rc, text);
  };
  if (!s || !pixels || width <= 0 || height <= 0)
    return fail(-1, "FAIL ui canvas args");
  const uint32_t w = static_cast<uint32_t>(width);
  const uint32_t h = static_cast<uint32_t>(height);
  const VkDeviceSize bytes = static_cast<VkDeviceSize>(w) * h * 4;
  const VkResult kOutOfDate = VK_ERROR_OUT_OF_DATE_KHR;
  const VkResult kSuboptimal = VK_SUBOPTIMAL_KHR;
  if (s->submitted) {
    VkResult wr =
        s->wait_for_fences(s->device, 1, &s->fence, VK_TRUE, kTimeoutNs);
    if (wr != VK_SUCCESS) return fail_vk(-1, wr, "ui fence wait");
    s->submitted = false;
  }
  char why[160] = {};
  if (!ensure_ui_ready(s, w, h, why, sizeof(why))) {
    char buf[224];
    std::snprintf(buf, sizeof(buf), "FAIL ui resources: %s",
                  why[0] ? why : "unknown");
    return fail(-1, buf);
  }
  if (bytes != s->ui_staging_size || !s->ui_staging_mem)
    return fail(-1, "FAIL ui staging size mismatch");
  void* mapped = nullptr;
  VkResult mr =
      s->map_memory(s->device, s->ui_staging_mem, 0, bytes, 0, &mapped);
  if (mr != VK_SUCCESS || !mapped) return fail_vk(-1, mr, "ui staging map");
  auto* dst = static_cast<unsigned char*>(mapped);
  for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i) {
    unsigned int c = pixels[i];
    dst[i * 4 + 0] = static_cast<unsigned char>((c >> 16) & 0xFFu);
    dst[i * 4 + 1] = static_cast<unsigned char>((c >> 8) & 0xFFu);
    dst[i * 4 + 2] = static_cast<unsigned char>(c & 0xFFu);
    dst[i * 4 + 3] = 0xFFu;
  }
  s->unmap_memory(s->device, s->ui_staging_mem);

  uint32_t index = 0;
  VkResult acq = VK_SUCCESS;
  for (int attempt = 0; attempt < 2; ++attempt) {
    acq = s->acquire_next_image(s->device, s->swapchain, kTimeoutNs,
                                s->image_available, VK_NULL_HANDLE, &index);
    if (acq != kOutOfDate || attempt != 0) break;
    int rrc = recreate_swapchain(s, why, sizeof(why));
    if (rrc != 0) {
      char rb[64];
      format_vk_result(rb, sizeof(rb), acq);
      char buf[224];
      std::snprintf(buf, sizeof(buf),
                    "FAIL ui swapchain recreate after acquire %s: %s", rb,
                    why[0] ? why : "unknown error");
      return fail(-2, buf);
    }
  }
  if (acq == kOutOfDate) {
    char rb[64];
    format_vk_result(rb, sizeof(rb), acq);
    char buf[224];
    std::snprintf(buf, sizeof(buf),
                  "FAIL ui acquire image after swapchain recreate: %s", rb);
    return fail(-2, buf);
  }
  if (acq != VK_SUCCESS && acq != kSuboptimal)
    return fail_vk(-1, acq, "ui acquire image");
  VkResult recreate_result = acq == kSuboptimal ? acq : VK_SUCCESS;
  if (index >= s->image_count || !s->framebuffers[index])
    return fail(-2, "FAIL ui bad swapchain image index");
  if (!create_ui_pipeline(s, why, sizeof(why))) {
    char buf[224];
    std::snprintf(buf, sizeof(buf), "FAIL ui pipeline: %s",
                  why[0] ? why : "unknown");
    return fail(-1, buf);
  }
  VkResult rfr = s->reset_fences(s->device, 1, &s->fence);
  if (rfr != VK_SUCCESS) return fail_vk(-2, rfr, "ui reset fence");
  VkResult rcb = s->reset_command_buffer(s->cmd, 0);
  if (rcb != VK_SUCCESS)
    return fail_vk(-2, rcb, "ui reset command buffer");
  VkCommandBufferBeginInfo bi{};
  bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  VkResult br = s->begin_command_buffer(s->cmd, &bi);
  if (br != VK_SUCCESS) return fail_vk(-2, br, "ui begin command buffer");

  VkImageMemoryBarrier barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = s->ui_image;
  barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  barrier.subresourceRange.levelCount = 1;
  barrier.subresourceRange.layerCount = 1;
  barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  s->cmd_pipeline_barrier(s->cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                          VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0,
                          nullptr, 1, &barrier);
  VkBufferImageCopy region{};
  region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  region.imageSubresource.layerCount = 1;
  region.imageExtent = {w, h, 1};
  s->cmd_copy_buffer_to_image(s->cmd, s->ui_staging, s->ui_image,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                              &region);
  barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  s->cmd_pipeline_barrier(s->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr,
                          0, nullptr, 1, &barrier);

  VkClearValue clear{};
  clear.color.float32[3] = 1.0f;
  VkRenderPassBeginInfo rbi{};
  rbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
  rbi.renderPass = s->render_pass;
  rbi.framebuffer = s->framebuffers[index];
  rbi.renderArea.extent = s->extent;
  rbi.clearValueCount = 1;
  rbi.pClearValues = &clear;
  s->cmd_begin_render_pass(s->cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);
  s->cmd_bind_pipeline(s->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, s->ui_pipeline);
  s->cmd_bind_descriptor_sets(s->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              s->ui_pipeline_layout, 0, 1, &s->ui_desc_set, 0,
                              nullptr);
  s->cmd_draw(s->cmd, 3, 1, 0, 0);
  s->cmd_end_render_pass(s->cmd);
  VkResult er = s->end_command_buffer(s->cmd);
  if (er != VK_SUCCESS) return fail_vk(-2, er, "ui end command buffer");

  VkPipelineStageFlags wait_stage =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  VkSubmitInfo si{};
  si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
  si.waitSemaphoreCount = 1;
  si.pWaitSemaphores = &s->image_available;
  si.pWaitDstStageMask = &wait_stage;
  si.commandBufferCount = 1;
  si.pCommandBuffers = &s->cmd;
  si.signalSemaphoreCount = 1;
  si.pSignalSemaphores = &s->render_finished;
  VkResult qr = s->queue_submit(s->queue, 1, &si, s->fence);
  if (qr != VK_SUCCESS) return fail_vk(-2, qr, "ui queue submit");
  s->submitted = true;
  VkResult wr =
      s->wait_for_fences(s->device, 1, &s->fence, VK_TRUE, kTimeoutNs);
  if (wr != VK_SUCCESS) return fail_vk(-1, wr, "ui render fence wait");
  VkPresentInfoKHR pi{};
  pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
  pi.waitSemaphoreCount = 1;
  pi.pWaitSemaphores = &s->render_finished;
  pi.swapchainCount = 1;
  pi.pSwapchains = &s->swapchain;
  pi.pImageIndices = &index;
  VkResult pr = s->queue_present(s->queue, &pi);
  s->queue_wait_idle(s->queue);
  if (pr != VK_SUCCESS && pr != kSuboptimal && pr != kOutOfDate)
    return fail_vk(-2, pr, "ui present");
  if (pr == kOutOfDate || pr == kSuboptimal ||
      recreate_result != VK_SUCCESS) {
    if (pr != VK_SUCCESS) recreate_result = pr;
    int rrc = recreate_swapchain(s, why, sizeof(why));
    if (rrc != 0) {
      char rb[64];
      format_vk_result(rb, sizeof(rb), recreate_result);
      char buf[224];
      std::snprintf(buf, sizeof(buf),
                    "FAIL ui swapchain recreate after present %s: %s", rb,
                    why[0] ? why : "unknown error");
      return fail(-2, buf);
    }
  }
  s->frame++;
  if (report && cap > 0) {
    std::snprintf(report, cap, "PASS ui provider=%s size=%ux%u frame=%u",
                  s->provider, s->extent.width, s->extent.height, s->frame);
  }
  return 0;
}

}  // namespace
}  // namespace pocketnt::vk

extern "C" PocketntVkSurface* pocketnt_vk_surface_create(void* native_window,
                                                         char* report,
                                                         int cap) {
  using namespace pocketnt::vk;
  if (!native_window) {
    set_report(report, cap, "FAIL no native window");
    return nullptr;
  }
  CandidateList list;
  discover_candidates(&list);
  char reasons[360] = {};
  for (int i = 0; i < list.count; ++i) {
    auto* s = new (std::nothrow) PocketntVkSurface();
    if (!s) break;
    char why[96] = {};
    int rc = init_state(s, list.items[i], native_window, why, sizeof(why));
    if (rc == 0) {
      char rwhy[240] = {};
      int rrc = render_frame(s, rwhy, sizeof(rwhy));
      if (rrc == 0) {
        set_report(report, cap, rwhy);
        return s;
      }
      const char* text = rwhy[0] ? rwhy : "surface render failed";
      if (std::strncmp(text, "FAIL ", 5) == 0) text += 5;
      append_reason(reasons, sizeof(reasons), list.items[i].provider, text);
      destroy_state(s);
    } else {
      append_reason(reasons, sizeof(reasons), list.items[i].provider,
                    why[0] ? why : "surface init failed");
      destroy_state(s);
    }
  }
  char out[400];
  std::snprintf(out, sizeof(out), "FAIL %s",
                reasons[0] ? reasons : "no Vulkan surface candidate");
  set_report(report, cap, out);
  return nullptr;
}

extern "C" int pocketnt_vk_surface_render(PocketntVkSurface* surface,
                                          char* report, int cap) {
#ifdef POCKETNT_HAVE_VULKAN
  using namespace pocketnt::vk;
  if (!surface) {
    set_report(report, cap, "FAIL no surface");
    return -1;
  }
  return render_frame(surface, report, cap);
#else
  (void)surface;
  set_report(report, cap, "FAIL no Vulkan surface in host build");
  return -1;
#endif
}

extern "C" int pocketnt_vk_surface_present_canvas(PocketntVkSurface* surface,
                                                   const unsigned int* pixels,
                                                   int width, int height,
                                                   char* report, int cap) {
#ifdef POCKETNT_HAVE_VULKAN
  using namespace pocketnt::vk;
  if (!surface) {
    set_report(report, cap, "FAIL no surface");
    return -1;
  }
  return present_canvas(surface, pixels, width, height, report, cap);
#else
  (void)surface;
  (void)pixels;
  (void)width;
  (void)height;
  if (report && cap > 0)
    std::snprintf(report, cap, "FAIL no Vulkan surface in host build");
  return -1;
#endif
}

extern "C" void pocketnt_vk_surface_destroy(PocketntVkSurface* surface) {
#ifdef POCKETNT_HAVE_VULKAN
  pocketnt::vk::destroy_state(surface);
#else
  (void)surface;
#endif
}

#else  // POCKETNT_HAVE_VULKAN

extern "C" PocketntVkSurface* pocketnt_vk_surface_create(void* native_window,
                                                         char* report,
                                                         int cap) {
  (void)native_window;
  if (report && cap > 0)
    std::snprintf(report, cap, "FAIL no Vulkan surface in host build");
  return nullptr;
}

extern "C" int pocketnt_vk_surface_render(PocketntVkSurface* surface,
                                          char* report, int cap) {
  (void)surface;
  if (report && cap > 0)
    std::snprintf(report, cap, "FAIL no Vulkan surface in host build");
  return -1;
}

extern "C" int pocketnt_vk_surface_present_canvas(PocketntVkSurface* surface,
                                                   const unsigned int* pixels,
                                                   int width, int height,
                                                   char* report, int cap) {
  (void)surface;
  (void)pixels;
  (void)width;
  (void)height;
  if (report && cap > 0)
    std::snprintf(report, cap, "FAIL no Vulkan surface in host build");
  return -1;
}

extern "C" void pocketnt_vk_surface_destroy(PocketntVkSurface* surface) {
  (void)surface;
}

#endif  // POCKETNT_HAVE_VULKAN
