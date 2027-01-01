#pragma once
#include <cstdint>

/* Compiled with NDK r27c glslc: glslc --target-env=vulkan1.0 -mfmt=c */
namespace pocketnt::vk::shaders {

static const uint32_t kTriangleVert[] =
#include "tri_vert.inc"
;

static const uint32_t kTriangleFrag[] =
#include "tri_frag.inc"
;

/* Fullscreen textured triangle used to present CPU-rendered UI frames through
 * the Vulkan swapchain (same glslc flags as above). */
static const uint32_t kUiVert[] =
#include "ui_vert.inc"
;

static const uint32_t kUiFrag[] =
#include "ui_frag.inc"
;

}  // namespace pocketnt::vk::shaders
