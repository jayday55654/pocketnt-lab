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

}  // namespace pocketnt::vk::shaders
