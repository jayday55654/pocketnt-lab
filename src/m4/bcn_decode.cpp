#include "bcn_decode.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace pocketnt::m4 {
namespace {

#include "bcn_tables.inc"

class BitReader {
 public:
  explicit BitReader(const uint8_t* data) : data_(data) {}

  uint32_t read(int bits) {
    uint32_t value = 0;
    for (int i = 0; i < bits; ++i) {
      size_t p = pos_++;
      if (p < 128) {
        value |= ((data_[p >> 3] >> (p & 7)) & 1u) << i;
      }
    }
    return value;
  }

  uint32_t read_reversed(int bits) {
    uint32_t value = read(bits);
    uint32_t out = 0;
    for (int i = 0; i < bits; ++i) {
      out = (out << 1) | (value & 1u);
      value >>= 1;
    }
    return out;
  }

 private:
  const uint8_t* data_;
  size_t pos_ = 0;
};

int interpolate64(int a, int b, const int* weights, int index) {
  return (a * (64 - weights[index]) + b * weights[index] + 32) >> 6;
}

int sign_extend(int value, int bits) {
  int sign = 1 << (bits - 1);
  return (value ^ sign) - sign;
}

float half_to_float(uint16_t h) {
  unsigned sign = h >> 15;
  unsigned exp = (h >> 10) & 0x1f;
  unsigned mant = h & 0x3ff;
  float v;
  if (exp == 0) {
    v = mant == 0 ? 0.0f : std::ldexp(static_cast<float>(mant), -24);
  } else if (exp == 31) {
    v = mant == 0 ? std::numeric_limits<float>::infinity()
                  : std::numeric_limits<float>::quiet_NaN();
  } else {
    v = std::ldexp(1.0f + static_cast<float>(mant) / 1024.0f,
                   static_cast<int>(exp) - 15);
  }
  return sign ? -v : v;
}

uint8_t hdr_to_srgb8(int half_bits) {
  float linear = half_to_float(static_cast<uint16_t>(half_bits));
  if (!(linear > 0.0f)) return 0;
  if (linear > 1.0f) linear = 1.0f;
  int v = static_cast<int>(std::lround(linear * 255.0f));
  if (v < 0) v = 0;
  if (v > 255) v = 255;
  return static_cast<uint8_t>(v);
}

const int kWeight2[4] = {0, 21, 43, 64};
const int kWeight3[8] = {0, 9, 18, 27, 37, 46, 55, 64};
const int kWeight4[16] = {0,  4,  9,  13, 17, 21, 26, 30,
                          34, 38, 43, 47, 51, 55, 60, 64};

const int* weight_table(int bits) {
  if (bits == 2) return kWeight2;
  if (bits == 3) return kWeight3;
  return kWeight4;
}

void fill_rgb_alpha_zero(uint8_t rgba[64], uint8_t alpha) {
  for (int i = 0; i < 16; ++i) {
    rgba[i * 4] = 0;
    rgba[i * 4 + 1] = 0;
    rgba[i * 4 + 2] = 0;
    rgba[i * 4 + 3] = alpha;
  }
}

void decode_bc6h_block(const uint8_t* block, uint8_t rgba[64]) {
  // BC6H (unsigned / UFLOAT layout): HDR endpoints are decoded to half
  // precision, then clamped to linear [0, 1] and mapped to 8-bit RGBA.
  static const uint8_t kWidthBits[14] = {10, 7, 11, 11, 11, 9, 8,
                                         8,  8, 6, 10, 11, 12, 16};
  static const uint8_t kRedDeltaBits[14] = {5, 6, 5, 4, 4, 5, 6,
                                            5, 5, 6, 10, 9, 8, 4};
  static const uint8_t kGreenDeltaBits[14] = {5, 6, 4, 5, 4, 5, 5,
                                              6, 5, 6, 10, 9, 8, 4};
  static const uint8_t kBlueDeltaBits[14] = {5, 6, 4, 4, 5, 5, 5,
                                             5, 6, 6, 10, 9, 8, 4};
  BitReader br(block);
  uint32_t prefix = br.read(2);
  uint32_t mode_code = prefix <= 1 ? prefix : (prefix | (br.read(3) << 2));
  int mode;
  switch (mode_code) {
    case 0: mode = 0; break;
    case 1: mode = 1; break;
    case 2: mode = 2; break;
    case 6: mode = 3; break;
    case 10: mode = 4; break;
    case 14: mode = 5; break;
    case 18: mode = 6; break;
    case 22: mode = 7; break;
    case 26: mode = 8; break;
    case 30: mode = 9; break;
    case 3: mode = 10; break;
    case 7: mode = 11; break;
    case 11: mode = 12; break;
    case 15: mode = 13; break;
    default: mode = 255; break;
  }
  if (mode == 255) {
    fill_rgb_alpha_zero(rgba, 255);
    return;
  }

  int r[4] = {0, 0, 0, 0};
  int g[4] = {0, 0, 0, 0};
  int b[4] = {0, 0, 0, 0};
  int partition = 0;

  switch (mode_code) {
    case 0:
      g[2] |= br.read(1) << 4;
      b[2] |= br.read(1) << 4;
      b[3] |= br.read(1) << 4;
      r[0] |= br.read(10);
      g[0] |= br.read(10);
      b[0] |= br.read(10);
      r[1] |= br.read(5);
      g[3] |= br.read(1) << 4;
      g[2] |= br.read(4);
      g[1] |= br.read(5);
      b[3] |= br.read(1);
      g[3] |= br.read(4);
      b[1] |= br.read(5);
      b[3] |= br.read(1) << 1;
      b[2] |= br.read(4);
      r[2] |= br.read(5);
      b[3] |= br.read(1) << 2;
      r[3] |= br.read(5);
      b[3] |= br.read(1) << 3;
      partition = br.read(5);
      break;
    case 1:
      g[2] |= br.read(1) << 5;
      g[3] |= br.read(1) << 4;
      g[3] |= br.read(1) << 5;
      r[0] |= br.read(7);
      b[3] |= br.read(1);
      b[3] |= br.read(1) << 1;
      b[2] |= br.read(1) << 4;
      g[0] |= br.read(7);
      b[2] |= br.read(1) << 5;
      b[3] |= br.read(1) << 2;
      g[2] |= br.read(1) << 4;
      b[0] |= br.read(7);
      b[3] |= br.read(1) << 3;
      b[3] |= br.read(1) << 5;
      b[3] |= br.read(1) << 4;
      r[1] |= br.read(6);
      g[2] |= br.read(4);
      g[1] |= br.read(6);
      g[3] |= br.read(4);
      b[1] |= br.read(6);
      b[2] |= br.read(4);
      r[2] |= br.read(6);
      r[3] |= br.read(6);
      partition = br.read(5);
      break;
    case 2:
      r[0] |= br.read(10);
      g[0] |= br.read(10);
      b[0] |= br.read(10);
      r[1] |= br.read(5);
      r[0] |= br.read(1) << 10;
      g[2] |= br.read(4);
      g[1] |= br.read(4);
      g[0] |= br.read(1) << 10;
      b[3] |= br.read(1);
      g[3] |= br.read(4);
      b[1] |= br.read(4);
      b[0] |= br.read(1) << 10;
      b[3] |= br.read(1) << 1;
      b[2] |= br.read(4);
      r[2] |= br.read(5);
      b[3] |= br.read(1) << 2;
      r[3] |= br.read(5);
      b[3] |= br.read(1) << 3;
      partition = br.read(5);
      break;
    case 3:
      r[0] |= br.read(10);
      g[0] |= br.read(10);
      b[0] |= br.read(10);
      r[1] |= br.read(10);
      g[1] |= br.read(10);
      b[1] |= br.read(10);
      break;
    case 6:
      r[0] |= br.read(10);
      g[0] |= br.read(10);
      b[0] |= br.read(10);
      r[1] |= br.read(4);
      r[0] |= br.read(1) << 10;
      g[3] |= br.read(1) << 4;
      g[2] |= br.read(4);
      g[1] |= br.read(5);
      g[0] |= br.read(1) << 10;
      g[3] |= br.read(4);
      b[1] |= br.read(4);
      b[0] |= br.read(1) << 10;
      b[3] |= br.read(1) << 1;
      b[2] |= br.read(4);
      r[2] |= br.read(4);
      b[3] |= br.read(1);
      b[3] |= br.read(1) << 2;
      r[3] |= br.read(4);
      g[2] |= br.read(1) << 4;
      b[3] |= br.read(1) << 3;
      partition = br.read(5);
      break;
    case 7:
      r[0] |= br.read(10);
      g[0] |= br.read(10);
      b[0] |= br.read(10);
      r[1] |= br.read(9);
      r[0] |= br.read(1) << 10;
      g[1] |= br.read(9);
      g[0] |= br.read(1) << 10;
      b[1] |= br.read(9);
      b[0] |= br.read(1) << 10;
      break;
    case 10:
      r[0] |= br.read(10);
      g[0] |= br.read(10);
      b[0] |= br.read(10);
      r[1] |= br.read(4);
      r[0] |= br.read(1) << 10;
      b[2] |= br.read(1) << 4;
      g[2] |= br.read(4);
      g[1] |= br.read(4);
      g[0] |= br.read(1) << 10;
      b[3] |= br.read(1);
      g[3] |= br.read(4);
      b[1] |= br.read(5);
      b[0] |= br.read(1) << 10;
      b[2] |= br.read(4);
      r[2] |= br.read(4);
      b[3] |= br.read(1) << 1;
      b[3] |= br.read(1) << 2;
      r[3] |= br.read(4);
      b[3] |= br.read(1) << 4;
      b[3] |= br.read(1) << 3;
      partition = br.read(5);
      break;
    case 11:
      r[0] |= br.read(10);
      g[0] |= br.read(10);
      b[0] |= br.read(10);
      r[1] |= br.read(8);
      r[0] |= br.read_reversed(2) << 10;
      g[1] |= br.read(8);
      g[0] |= br.read_reversed(2) << 10;
      b[1] |= br.read(8);
      b[0] |= br.read_reversed(2) << 10;
      break;
    case 14:
      r[0] |= br.read(9);
      b[2] |= br.read(1) << 4;
      g[0] |= br.read(9);
      g[2] |= br.read(1) << 4;
      b[0] |= br.read(9);
      b[3] |= br.read(1) << 4;
      r[1] |= br.read(5);
      g[3] |= br.read(1) << 4;
      g[2] |= br.read(4);
      g[1] |= br.read(5);
      b[3] |= br.read(1);
      g[3] |= br.read(4);
      b[1] |= br.read(5);
      b[3] |= br.read(1) << 1;
      b[2] |= br.read(4);
      r[2] |= br.read(5);
      b[3] |= br.read(1) << 2;
      r[3] |= br.read(5);
      b[3] |= br.read(1) << 3;
      partition = br.read(5);
      break;
    case 15:
      r[0] |= br.read(10);
      g[0] |= br.read(10);
      b[0] |= br.read(10);
      r[1] |= br.read(4);
      r[0] |= br.read_reversed(6) << 10;
      g[1] |= br.read(4);
      g[0] |= br.read_reversed(6) << 10;
      b[1] |= br.read(4);
      b[0] |= br.read_reversed(6) << 10;
      break;
    case 18:
      r[0] |= br.read(8);
      g[3] |= br.read(1) << 4;
      b[2] |= br.read(1) << 4;
      g[0] |= br.read(8);
      b[3] |= br.read(1) << 2;
      g[2] |= br.read(1) << 4;
      b[0] |= br.read(8);
      b[3] |= br.read(1) << 3;
      b[3] |= br.read(1) << 4;
      r[1] |= br.read(6);
      g[2] |= br.read(4);
      g[1] |= br.read(5);
      b[3] |= br.read(1);
      g[3] |= br.read(4);
      b[1] |= br.read(5);
      b[3] |= br.read(1) << 1;
      b[2] |= br.read(4);
      r[2] |= br.read(6);
      r[3] |= br.read(6);
      partition = br.read(5);
      break;
    case 22:
      r[0] |= br.read(8);
      b[3] |= br.read(1);
      b[2] |= br.read(1) << 4;
      g[0] |= br.read(8);
      g[2] |= br.read(1) << 5;
      g[2] |= br.read(1) << 4;
      b[0] |= br.read(8);
      g[3] |= br.read(1) << 5;
      b[3] |= br.read(1) << 4;
      r[1] |= br.read(5);
      g[3] |= br.read(1) << 4;
      g[2] |= br.read(4);
      g[1] |= br.read(6);
      g[3] |= br.read(4);
      b[1] |= br.read(5);
      b[3] |= br.read(1) << 1;
      b[2] |= br.read(4);
      r[2] |= br.read(5);
      b[3] |= br.read(1) << 2;
      r[3] |= br.read(5);
      b[3] |= br.read(1) << 3;
      partition = br.read(5);
      break;
    case 26:
      r[0] |= br.read(8);
      b[3] |= br.read(1) << 1;
      b[2] |= br.read(1) << 4;
      g[0] |= br.read(8);
      b[2] |= br.read(1) << 5;
      g[2] |= br.read(1) << 4;
      b[0] |= br.read(8);
      b[3] |= br.read(1) << 5;
      b[3] |= br.read(1) << 4;
      r[1] |= br.read(5);
      g[3] |= br.read(1) << 4;
      g[2] |= br.read(4);
      g[1] |= br.read(5);
      b[3] |= br.read(1);
      g[3] |= br.read(4);
      b[1] |= br.read(6);
      b[2] |= br.read(4);
      r[2] |= br.read(5);
      b[3] |= br.read(1) << 2;
      r[3] |= br.read(5);
      b[3] |= br.read(1) << 3;
      partition = br.read(5);
      break;
    case 30:
      r[0] |= br.read(6);
      g[3] |= br.read(1) << 4;
      b[3] |= br.read(1);
      b[3] |= br.read(1) << 1;
      b[2] |= br.read(1) << 4;
      g[0] |= br.read(6);
      g[2] |= br.read(1) << 5;
      b[2] |= br.read(1) << 5;
      b[3] |= br.read(1) << 2;
      g[2] |= br.read(1) << 4;
      b[0] |= br.read(6);
      g[3] |= br.read(1) << 5;
      b[3] |= br.read(1) << 3;
      b[3] |= br.read(1) << 5;
      b[3] |= br.read(1) << 4;
      r[1] |= br.read(6);
      g[2] |= br.read(4);
      g[1] |= br.read(6);
      g[3] |= br.read(4);
      b[1] |= br.read(6);
      b[2] |= br.read(4);
      r[2] |= br.read(6);
      r[3] |= br.read(6);
      partition = br.read(5);
      break;
    default:
      fill_rgb_alpha_zero(rgba, 255);
      return;
  }

  int width_bits = kWidthBits[mode];
  int subsets = mode >= 10 ? 1 : 2;
  int endpoint_count = subsets * 2;
  bool explicit_endpoints = (mode == 9 || mode == 10);
  int mask = (1 << width_bits) - 1;
  if (!explicit_endpoints) {
    for (int i = 1; i < endpoint_count; ++i) {
      int dr = sign_extend(r[i], kRedDeltaBits[mode]);
      int dg = sign_extend(g[i], kGreenDeltaBits[mode]);
      int db = sign_extend(b[i], kBlueDeltaBits[mode]);
      r[i] = (dr + r[0]) & mask;
      g[i] = (dg + g[0]) & mask;
      b[i] = (db + b[0]) & mask;
    }
  }

  int uq[4][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
  for (int i = 0; i < endpoint_count; ++i) {
    int vals[3] = {r[i], g[i], b[i]};
    for (int c = 0; c < 3; ++c) {
      int v = vals[c];
      int out;
      if (width_bits >= 15) {
        out = v;
      } else if (v == 0) {
        out = 0;
      } else if (v == mask) {
        out = 0xffff;
      } else {
        out = ((v << 16) + 0x8000) >> width_bits;
      }
      uq[i][c] = out;
    }
  }

  const int* weights = weight_table(subsets == 1 ? 4 : 3);
  int index_bits = subsets == 1 ? 4 : 3;
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      uint8_t part =
          subsets == 1 ? (i == 0 && j == 0 ? 0x80 : 0x00)
                       : kPartition2[partition & 31][i * 4 + j];
      int bits = index_bits - ((part & 0x80) ? 1 : 0);
      int index = static_cast<int>(br.read(bits));
      int subset = part & 1;
      int e0 = subset * 2;
      int e1 = e0 + 1;
      int half[3];
      for (int c = 0; c < 3; ++c) {
        int value = interpolate64(uq[e0][c], uq[e1][c], weights, index);
        half[c] = (value * 31) >> 6;
      }
      int pix = (i * 4 + j) * 4;
      rgba[pix] = hdr_to_srgb8(half[0]);
      rgba[pix + 1] = hdr_to_srgb8(half[1]);
      rgba[pix + 2] = hdr_to_srgb8(half[2]);
      rgba[pix + 3] = 255;
    }
  }
}

void decode_bc7_block(const uint8_t* block, uint8_t rgba[64]) {
  static const uint8_t kColorBits[8] = {4, 6, 5, 7, 5, 7, 7, 5};
  static const uint8_t kAlphaBits[8] = {0, 0, 0, 0, 6, 8, 7, 5};
  static const uint8_t kHasPBits = 0xcb;

  BitReader br(block);
  int mode = 0;
  while (mode < 8 && br.read(1) == 0) ++mode;
  if (mode >= 8) {
    std::memset(rgba, 0, 64);
    return;
  }

  int partitions = 1;
  int partition = 0;
  if (mode == 0 || mode == 1 || mode == 2 || mode == 3 || mode == 7) {
    partitions = (mode == 0 || mode == 2) ? 3 : 2;
    partition = static_cast<int>(br.read(mode == 0 ? 4 : 6));
  }

  int rotation = 0;
  int index_selection = 0;
  if (mode == 4 || mode == 5) {
    rotation = static_cast<int>(br.read(2));
    if (mode == 4) index_selection = static_cast<int>(br.read(1));
  }

  int endpoints = partitions * 2;
  int ep[6][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0},
                  {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}};
  for (int c = 0; c < 3; ++c) {
    for (int e = 0; e < endpoints; ++e) {
      ep[e][c] = static_cast<int>(br.read(kColorBits[mode]));
    }
  }
  if (kAlphaBits[mode] > 0) {
    for (int e = 0; e < endpoints; ++e) {
      ep[e][3] = static_cast<int>(br.read(kAlphaBits[mode]));
    }
  }

  bool has_p = ((kHasPBits >> mode) & 1) != 0;
  if (has_p) {
    for (int e = 0; e < endpoints; ++e) {
      for (int c = 0; c < 4; ++c) ep[e][c] <<= 1;
    }
    if (mode == 1) {
      int p0 = static_cast<int>(br.read(1));
      int p1 = static_cast<int>(br.read(1));
      for (int c = 0; c < 3; ++c) {
        ep[0][c] |= p0;
        ep[1][c] |= p0;
        ep[2][c] |= p1;
        ep[3][c] |= p1;
      }
    } else {
      for (int e = 0; e < endpoints; ++e) {
        int p = static_cast<int>(br.read(1));
        for (int c = 0; c < 4; ++c) ep[e][c] |= p;
      }
    }
  }

  int cbits = kColorBits[mode] + (has_p ? 1 : 0);
  for (int e = 0; e < endpoints; ++e) {
    for (int c = 0; c < 3; ++c) {
      int v = ep[e][c] << (8 - cbits);
      ep[e][c] = v | (v >> cbits);
    }
  }
  if (kAlphaBits[mode] == 0) {
    for (int e = 0; e < endpoints; ++e) ep[e][3] = 255;
  } else {
    int abits = kAlphaBits[mode] + (has_p ? 1 : 0);
    for (int e = 0; e < endpoints; ++e) {
      int v = ep[e][3] << (8 - abits);
      ep[e][3] = v | (v >> abits);
    }
  }

  int primary_bits = (mode == 0 || mode == 1) ? 3 : (mode == 6 ? 4 : 2);
  int secondary_bits = mode == 4 ? 3 : (mode == 5 ? 2 : 0);
  const int* primary_weights = weight_table(primary_bits);
  const int* secondary_weights =
      secondary_bits > 0 ? weight_table(secondary_bits) : nullptr;

  uint8_t primary_index[16] = {};
  uint8_t pixel_part[16] = {};
  for (int pix = 0; pix < 16; ++pix) {
    uint8_t part;
    if (partitions == 1) {
      part = pix == 0 ? 0x80 : 0x00;
    } else if (partitions == 2) {
      part = kPartition2[partition][pix];
    } else {
      part = kPartition3[partition][pix];
    }
    pixel_part[pix] = part;
    int bits = primary_bits - ((part & 0x80) ? 1 : 0);
    primary_index[pix] = static_cast<uint8_t>(br.read(bits));
  }

  for (int pix = 0; pix < 16; ++pix) {
    int idx1 = primary_index[pix];
    int idx2 = 0;
    if (secondary_bits > 0) {
      int bits = secondary_bits - (pix == 0 ? 1 : 0);
      idx2 = static_cast<int>(br.read(bits));
    }
    int subset = pixel_part[pix] & 3;
    int e0 = subset * 2;
    int e1 = e0 + 1;
    int r, g, b, a;
    if (secondary_bits == 0) {
      r = interpolate64(ep[e0][0], ep[e1][0], primary_weights, idx1);
      g = interpolate64(ep[e0][1], ep[e1][1], primary_weights, idx1);
      b = interpolate64(ep[e0][2], ep[e1][2], primary_weights, idx1);
      a = interpolate64(ep[e0][3], ep[e1][3], primary_weights, idx1);
    } else if (index_selection == 0) {
      r = interpolate64(ep[e0][0], ep[e1][0], primary_weights, idx1);
      g = interpolate64(ep[e0][1], ep[e1][1], primary_weights, idx1);
      b = interpolate64(ep[e0][2], ep[e1][2], primary_weights, idx1);
      a = interpolate64(ep[e0][3], ep[e1][3], secondary_weights, idx2);
    } else {
      r = interpolate64(ep[e0][0], ep[e1][0], secondary_weights, idx2);
      g = interpolate64(ep[e0][1], ep[e1][1], secondary_weights, idx2);
      b = interpolate64(ep[e0][2], ep[e1][2], secondary_weights, idx2);
      a = interpolate64(ep[e0][3], ep[e1][3], primary_weights, idx1);
    }
    if (rotation == 1) {
      int t = a;
      a = r;
      r = t;
    } else if (rotation == 2) {
      int t = a;
      a = g;
      g = t;
    } else if (rotation == 3) {
      int t = a;
      a = b;
      b = t;
    }
    rgba[pix * 4] = static_cast<uint8_t>(r);
    rgba[pix * 4 + 1] = static_cast<uint8_t>(g);
    rgba[pix * 4 + 2] = static_cast<uint8_t>(b);
    rgba[pix * 4 + 3] = static_cast<uint8_t>(a);
  }
}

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
      return true;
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
      decode_bc6h_block(block, rgba_out);
      return true;
    case BcnFormat::BC7:
      decode_bc7_block(block, rgba_out);
      return true;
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
