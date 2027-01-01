#include "bcn_decode.h"

#include <cstring>

namespace pocketnt::m4 {
namespace {

uint16_t rd16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

void unpack565(uint16_t c, uint8_t rgb[3]) {
  unsigned r = (c >> 11) & 0x1f;
  unsigned g = (c >> 5) & 0x3f;
  unsigned b = c & 0x1f;
  rgb[0] = static_cast<uint8_t>((r << 3) | (r >> 2));
  rgb[1] = static_cast<uint8_t>((g << 2) | (g >> 4));
  rgb[2] = static_cast<uint8_t>((b << 3) | (b >> 2));
}

uint8_t mix3(unsigned a, unsigned b) {
  return static_cast<uint8_t>((2 * a + b) / 3);
}

void decode_color_block(const uint8_t* block, bool allow_punch_through,
                        uint8_t rgba[64]) {
  uint16_t c0 = rd16(block);
  uint16_t c1 = rd16(block + 2);
  uint8_t e0[3];
  uint8_t e1[3];
  unpack565(c0, e0);
  unpack565(c1, e1);
  uint8_t palette[4][4];
  palette[0][0] = e0[0];
  palette[0][1] = e0[1];
  palette[0][2] = e0[2];
  palette[0][3] = 255;
  palette[1][0] = e1[0];
  palette[1][1] = e1[1];
  palette[1][2] = e1[2];
  palette[1][3] = 255;
  bool four_color = !allow_punch_through || c0 > c1;
  if (four_color) {
    for (int i = 0; i < 3; ++i) {
      palette[2][i] = mix3(e0[i], e1[i]);
      palette[3][i] = mix3(e1[i], e0[i]);
    }
    palette[2][3] = 255;
    palette[3][3] = 255;
  } else {
    palette[2][0] = static_cast<uint8_t>((static_cast<unsigned>(e0[0]) +
                                          e1[0]) /
                                         2);
    palette[2][1] = static_cast<uint8_t>((static_cast<unsigned>(e0[1]) +
                                          e1[1]) /
                                         2);
    palette[2][2] = static_cast<uint8_t>((static_cast<unsigned>(e0[2]) +
                                          e1[2]) /
                                         2);
    palette[2][3] = 255;
    palette[3][0] = 0;
    palette[3][1] = 0;
    palette[3][2] = 0;
    palette[3][3] = 0;
  }
  uint32_t bits = static_cast<uint32_t>(block[4]) |
                  (static_cast<uint32_t>(block[5]) << 8) |
                  (static_cast<uint32_t>(block[6]) << 16) |
                  (static_cast<uint32_t>(block[7]) << 24);
  for (int i = 0; i < 16; ++i) {
    unsigned idx = (bits >> (2 * i)) & 3u;
    std::memcpy(rgba + i * 4, palette[idx], 4);
  }
}

void decode_bc2_alpha(const uint8_t* block, uint8_t alpha[16]) {
  for (int i = 0; i < 16; ++i) {
    uint8_t byte = block[i / 2];
    unsigned nibble = (i % 2 == 0) ? (byte & 0x0f) : (byte >> 4);
    alpha[i] = static_cast<uint8_t>(nibble * 17);
  }
}

void decode_alpha_block(const uint8_t* block, uint8_t alpha[16]) {
  uint8_t a0 = block[0];
  uint8_t a1 = block[1];
  uint8_t palette[8];
  palette[0] = a0;
  palette[1] = a1;
  if (a0 > a1) {
    for (unsigned i = 1; i <= 6; ++i) {
      palette[1 + i] = static_cast<uint8_t>(
          ((7 - i) * a0 + i * a1) / 7);
    }
  } else {
    for (unsigned i = 1; i <= 4; ++i) {
      palette[1 + i] = static_cast<uint8_t>(
          ((5 - i) * a0 + i * a1) / 5);
    }
    palette[6] = 0;
    palette[7] = 255;
  }
  uint64_t bits = 0;
  for (int i = 0; i < 6; ++i) {
    bits |= static_cast<uint64_t>(block[2 + i]) << (8 * i);
  }
  for (int i = 0; i < 16; ++i) {
    unsigned idx = static_cast<unsigned>((bits >> (3 * i)) & 7u);
    alpha[i] = palette[idx];
  }
}

}  // namespace

int bcn_block_bytes(BcnFormat format) {
  switch (format) {
    case BcnFormat::BC1:
    case BcnFormat::BC4:
      return 8;
    case BcnFormat::BC2:
    case BcnFormat::BC3:
    case BcnFormat::BC5:
    case BcnFormat::BC6H:
    case BcnFormat::BC7:
      return 16;
  }
  return 0;
}

const char* bcn_format_name(BcnFormat format) {
  switch (format) {
    case BcnFormat::BC1: return "BC1";
    case BcnFormat::BC2: return "BC2";
    case BcnFormat::BC3: return "BC3";
    case BcnFormat::BC4: return "BC4";
    case BcnFormat::BC5: return "BC5";
    case BcnFormat::BC6H: return "BC6H";
    case BcnFormat::BC7: return "BC7";
  }
  return "unknown";
}

bool bcn_supported(BcnFormat format) {
  switch (format) {
    case BcnFormat::BC1:
    case BcnFormat::BC2:
    case BcnFormat::BC3:
    case BcnFormat::BC4:
    case BcnFormat::BC5:
      return true;
    case BcnFormat::BC6H:
    case BcnFormat::BC7:
      return false;
  }
  return false;
}

bool bcn_decode_block(BcnFormat format, const uint8_t* block,
                      uint8_t* rgba_out) {
  if (!block || !rgba_out) return false;
  switch (format) {
    case BcnFormat::BC1:
      decode_color_block(block, true, rgba_out);
      return true;
    case BcnFormat::BC2: {
      uint8_t alpha[16];
      decode_bc2_alpha(block, alpha);
      decode_color_block(block + 8, false, rgba_out);
      for (int i = 0; i < 16; ++i) rgba_out[i * 4 + 3] = alpha[i];
      return true;
    }
    case BcnFormat::BC3: {
      uint8_t alpha[16];
      decode_alpha_block(block, alpha);
      decode_color_block(block + 8, false, rgba_out);
      for (int i = 0; i < 16; ++i) rgba_out[i * 4 + 3] = alpha[i];
      return true;
    }
    case BcnFormat::BC4: {
      uint8_t alpha[16];
      decode_alpha_block(block, alpha);
      for (int i = 0; i < 16; ++i) {
        rgba_out[i * 4] = alpha[i];
        rgba_out[i * 4 + 1] = 0;
        rgba_out[i * 4 + 2] = 0;
        rgba_out[i * 4 + 3] = 255;
      }
      return true;
    }
    case BcnFormat::BC5: {
      uint8_t red[16];
      uint8_t green[16];
      decode_alpha_block(block, red);
      decode_alpha_block(block + 8, green);
      for (int i = 0; i < 16; ++i) {
        rgba_out[i * 4] = red[i];
        rgba_out[i * 4 + 1] = green[i];
        rgba_out[i * 4 + 2] = 0;
        rgba_out[i * 4 + 3] = 255;
      }
      return true;
    }
    case BcnFormat::BC6H:
    case BcnFormat::BC7:
      return false;
  }
  return false;
}

bool bcn_decode_image(BcnFormat format, const uint8_t* src, size_t src_size,
                      uint32_t width, uint32_t height, uint8_t* rgba_out,
                      size_t rgba_size) {
  int block_bytes = bcn_block_bytes(format);
  if (block_bytes == 0 || !bcn_supported(format)) return false;
  if (!src || !rgba_out || width == 0 || height == 0) return false;
  if (width > 16384 || height > 16384) return false;
  size_t blocks_x = (static_cast<size_t>(width) + 3) / 4;
  size_t blocks_y = (static_cast<size_t>(height) + 3) / 4;
  size_t needed = blocks_x * blocks_y * static_cast<size_t>(block_bytes);
  if (src_size < needed) return false;
  size_t out_needed =
      static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
  if (rgba_size < out_needed) return false;
  uint8_t block_rgba[64];
  for (size_t by = 0; by < blocks_y; ++by) {
    for (size_t bx = 0; bx < blocks_x; ++bx) {
      const uint8_t* block =
          src + (by * blocks_x + bx) * static_cast<size_t>(block_bytes);
      if (!bcn_decode_block(format, block, block_rgba)) return false;
      for (size_t py = 0; py < 4; ++py) {
        uint32_t y = static_cast<uint32_t>(by * 4 + py);
        if (y >= height) break;
        for (size_t px = 0; px < 4; ++px) {
          uint32_t x = static_cast<uint32_t>(bx * 4 + px);
          if (x >= width) break;
          std::memcpy(rgba_out +
                          (static_cast<size_t>(y) * width + x) * 4,
                      block_rgba + (py * 4 + px) * 4, 4);
        }
      }
    }
  }
  return true;
}

}  // namespace pocketnt::m4
