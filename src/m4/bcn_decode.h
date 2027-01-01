#pragma once
#include <cstddef>
#include <cstdint>

namespace pocketnt::m4 {

/* Software BCn block texture decoders for GPUs without native BCn support.
 * BC1-BC5, BC6H (unsigned half-float layout mapped to clamped 8-bit RGBA),
 * and BC7 (all 8 modes) are implemented. */

enum class BcnFormat : int {
  BC1 = 0,
  BC2 = 1,
  BC3 = 2,
  BC4 = 3,
  BC5 = 4,
  BC6H = 5,
  BC7 = 6,
};

/* Bytes per 4x4 block: 8 for BC1/BC4, 16 for BC2/BC3/BC5/BC6H/BC7. */
int bcn_block_bytes(BcnFormat format);
const char* bcn_format_name(BcnFormat format);
bool bcn_supported(BcnFormat format);

/* Decodes one 4x4 block to 16 RGBA8 pixels in row-major order (64 bytes).
 * BC1: RGB + 1-bit alpha (index 3 is transparent black when color0 <= color1).
 * BC2: RGB + 4-bit explicit alpha (nibble * 17).
 * BC3: RGB + interpolated 8-bit alpha.
 * BC4: single channel in R (G=B=0, A=255).
 * BC5: two channels in R and G (B=0, A=255).
 * BC6H: unsigned (UFLOAT) HDR endpoints decoded through half-float, clamped
 * to linear [0, 1] and rounded to 8-bit RGB, A=255. Reserved modes output
 * RGB 0 with A=255. BC7: all 8 modes, partitions, rotations, and dual index
 * planes as RGBA8; reserved mode 8 outputs transparent black.
 * BC2/BC3 color blocks always use the 4-color interpolation. Interpolation
 * uses truncating integer division. Returns false for a null pointer,
 * unsupported format, or unknown format. */
bool bcn_decode_block(BcnFormat format, const uint8_t* block,
                      uint8_t* rgba_out);

/* Decodes an image of ceil(width/4) x ceil(height/4) blocks. Edge blocks are
 * clipped to width x height. rgba_out must hold width*height*4 bytes. */
bool bcn_decode_image(BcnFormat format, const uint8_t* src, size_t src_size,
                      uint32_t width, uint32_t height, uint8_t* rgba_out,
                      size_t rgba_size);

}  // namespace pocketnt::m4
