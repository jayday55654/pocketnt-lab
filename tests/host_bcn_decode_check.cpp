#include "bcn_decode.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char* name) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++failures;
  }
}

void put16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xff);
  p[1] = static_cast<uint8_t>(v >> 8);
}

bool pixel_is(const uint8_t* rgba, int index, uint8_t r, uint8_t g, uint8_t b,
              uint8_t a) {
  const uint8_t* p = rgba + index * 4;
  return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

uint64_t fnv1a64(const uint8_t* data, size_t len) {
  uint64_t h = 0xcbf29ce484222325ULL;
  for (size_t i = 0; i < len; ++i) {
    h ^= data[i];
    h *= 0x100000001b3ULL;
  }
  return h;
}

}  // namespace

int main() {
  using pocketnt::m4::BcnFormat;
  using pocketnt::m4::bcn_block_bytes;
  using pocketnt::m4::bcn_decode_block;
  using pocketnt::m4::bcn_decode_image;
  using pocketnt::m4::bcn_format_name;
  using pocketnt::m4::bcn_supported;

  check(bcn_block_bytes(BcnFormat::BC1) == 8, "block bytes BC1");
  check(bcn_block_bytes(BcnFormat::BC4) == 8, "block bytes BC4");
  check(bcn_block_bytes(BcnFormat::BC2) == 16, "block bytes BC2");
  check(bcn_block_bytes(BcnFormat::BC3) == 16, "block bytes BC3");
  check(bcn_block_bytes(BcnFormat::BC5) == 16, "block bytes BC5");
  check(bcn_block_bytes(BcnFormat::BC6H) == 16, "block bytes BC6H");
  check(bcn_block_bytes(BcnFormat::BC7) == 16, "block bytes BC7");
  check(std::strcmp(bcn_format_name(BcnFormat::BC3), "BC3") == 0,
        "format name BC3");
  check(std::strcmp(bcn_format_name(BcnFormat::BC6H), "BC6H") == 0,
        "format name BC6H");
  check(std::strcmp(bcn_format_name(BcnFormat::BC7), "BC7") == 0,
        "format name BC7");
  check(bcn_supported(BcnFormat::BC1) && bcn_supported(BcnFormat::BC5),
        "BC1-BC5 supported");
  check(bcn_supported(BcnFormat::BC6H) && bcn_supported(BcnFormat::BC7),
        "BC6H/BC7 supported");

  uint8_t rgba[64] = {};
  // BC1: color0 = red (0xF800), color1 = blue (0x001F), color0 > color1 so
  // 4-color mode. Indices 0,1,2,3 repeated for every pixel row.
  uint8_t bc1[8] = {};
  put16(bc1, 0xF800);
  put16(bc1 + 2, 0x001F);
  // Pixel 0: index 0, pixel 1: index 1, pixel 2: index 2, pixel 3: index 3.
  // Bits (LSB first): 00 01 10 11 = 0b11100100 = 0xE4.
  const uint8_t repeat[4] = {0xE4, 0xE4, 0xE4, 0xE4};
  std::memcpy(bc1 + 4, repeat, 4);
  check(bcn_decode_block(BcnFormat::BC1, bc1, rgba), "BC1 block decode");
  check(pixel_is(rgba, 0, 255, 0, 0, 255), "BC1 index 0 red");
  check(pixel_is(rgba, 1, 0, 0, 255, 255), "BC1 index 1 blue");
  check(pixel_is(rgba, 2, 170, 0, 85, 255), "BC1 index 2 interpolated");
  check(pixel_is(rgba, 3, 85, 0, 170, 255), "BC1 index 3 interpolated");

  // BC1 3-color + punch-through mode: color0 <= color1, index 3 transparent.
  uint8_t bc1_punch[8] = {};
  put16(bc1_punch, 0x0000);     // black
  put16(bc1_punch + 2, 0xFFFF); // white
  // indices for 16 pixels all 3 => 0xFFFFFFFF in little-endian
  std::memset(bc1_punch + 4, 0xFF, 4);
  check(bcn_decode_block(BcnFormat::BC1, bc1_punch, rgba),
        "BC1 punch-through decode");
  check(pixel_is(rgba, 0, 0, 0, 0, 0), "BC1 punch-through index 3 transparent");
  // index 2 in 3-color mode is the midpoint
  uint8_t bc1_mid[8] = {};
  put16(bc1_mid, 0x0000);
  put16(bc1_mid + 2, 0xFFFF);
  // All pixels index 2: bits 10 repeated => 0xAAAAAAAA.
  std::memset(bc1_mid + 4, 0xAA, 4);
  check(bcn_decode_block(BcnFormat::BC1, bc1_mid, rgba),
        "BC1 mid decode");
  check(pixel_is(rgba, 0, 127, 127, 127, 255), "BC1 index 2 midpoint");

  // BC2: explicit alpha nibbles (0..15 repeated) + solid white color block.
  uint8_t bc2[16] = {};
  for (int i = 0; i < 8; ++i) {
    bc2[i] = static_cast<uint8_t>(((2 * i) & 0x0f) | (((2 * i + 1) & 0x0f) << 4));
  }
  put16(bc2 + 8, 0xFFFF);
  put16(bc2 + 10, 0x0000);
  check(bcn_decode_block(BcnFormat::BC2, bc2, rgba), "BC2 block decode");
  check(pixel_is(rgba, 0, 255, 255, 255, 0), "BC2 alpha 0");
  check(pixel_is(rgba, 1, 255, 255, 255, 17), "BC2 alpha 17");
  check(pixel_is(rgba, 15, 255, 255, 255, 255), "BC2 alpha 255");

  // BC3: alpha0 = 200, alpha1 = 100 (a0 > a1, 6 interpolated values).
  uint8_t bc3[16] = {};
  bc3[0] = 200;
  bc3[1] = 100;
  // index 2 for pixel 0: bits 010 at bit 0 -> 0x02; set index 7 at pixel 1.
  // indices: p0=2, p1=1, rest 0 -> low bits: 010 | 001<<3 = 0b001010 = 0x0A
  bc3[2] = 0x0A;
  put16(bc3 + 8, 0xFFFF);
  put16(bc3 + 10, 0x0000);
  // all color indices 0 => white (four-color mode, color0 white)
  check(bcn_decode_block(BcnFormat::BC3, bc3, rgba), "BC3 block decode");
  check(pixel_is(rgba, 0, 255, 255, 255, (6 * 200 + 100) / 7),
        "BC3 alpha interpolated index 2");
  check(pixel_is(rgba, 1, 255, 255, 255, 100), "BC3 alpha endpoint index 1");
  check(pixel_is(rgba, 2, 255, 255, 255, 200), "BC3 alpha endpoint index 0");

  // BC3 8-alpha mode (a0 <= a1): index 6 = 0, index 7 = 255.
  uint8_t bc3_8[16] = {};
  bc3_8[0] = 50;
  bc3_8[1] = 150;
  // p0 index 6, p1 index 7, rest 0: 110 | 111<<3 = 0b111110 = 0x3E
  bc3_8[2] = 0x3E;
  put16(bc3_8 + 8, 0xFFFF);
  put16(bc3_8 + 10, 0x0000);
  check(bcn_decode_block(BcnFormat::BC3, bc3_8, rgba), "BC3 8-alpha decode");
  check(pixel_is(rgba, 0, 255, 255, 255, 0), "BC3 8-alpha index 6 is 0");
  check(pixel_is(rgba, 1, 255, 255, 255, 255), "BC3 8-alpha index 7 is 255");
  check(pixel_is(rgba, 2, 255, 255, 255, 50), "BC3 8-alpha index 0 endpoint");

  // BC4: single channel in R.
  uint8_t bc4[8] = {};
  bc4[0] = 240;
  bc4[1] = 0;
  // p0 index 1 -> 0, p1 index 0 -> 240, p2 index 2 -> (6*240+0)/7 = 205
  // bits: 001 | 000<<3 | 010<<6 = 0b010000001 = 0x81
  bc4[2] = 0x81;
  check(bcn_decode_block(BcnFormat::BC4, bc4, rgba), "BC4 block decode");
  check(pixel_is(rgba, 0, 0, 0, 0, 255), "BC4 index 1 value 0");
  check(pixel_is(rgba, 1, 240, 0, 0, 255), "BC4 index 0 value 240");
  check(pixel_is(rgba, 2, 205, 0, 0, 255), "BC4 interpolated value 205");

  // BC5: red block then green block.
  uint8_t bc5[16] = {};
  bc5[0] = 200;
  bc5[1] = 0;
  bc5[2] = 0x01;  // pixel 0 index 1 (value 0)
  bc5[8] = 0;
  bc5[9] = 240;
  bc5[10] = 0x01; // pixel 0 green index 1 (value 240)
  check(bcn_decode_block(BcnFormat::BC5, bc5, rgba), "BC5 block decode");
  check(pixel_is(rgba, 0, 0, 240, 0, 255), "BC5 pixel 0 RG");
  check(pixel_is(rgba, 1, 200, 0, 0, 255), "BC5 pixel 1 RG");

  // BC6H and BC7: deterministic vectors covering every valid mode. Expected
  // digests were checked against an independent BPTC reference decoder.
  struct BlockVector {
    BcnFormat format;
    int tag;
    uint8_t block[16];
    uint64_t digest;
  };
  const BlockVector vectors[] = {
      {BcnFormat::BC7, 0, {0x95, 0x45, 0x56, 0xc7, 0x6d, 0x44, 0x41, 0x85, 0x0c, 0x1d, 0xc5, 0x20, 0xae, 0xa3, 0x38, 0xd2}, 0x9512435e8bac31d8ULL},
      {BcnFormat::BC7, 1, {0xda, 0x28, 0xee, 0x74, 0xcb, 0x1f, 0xb4, 0xfc, 0x46, 0xa7, 0xc2, 0x80, 0x80, 0x96, 0x20, 0xa4}, 0x5db32e42c093a339ULL},
      {BcnFormat::BC7, 2, {0xbc, 0xa4, 0xd2, 0x45, 0x9f, 0xf5, 0xfc, 0xeb, 0xb3, 0xb0, 0xa9, 0xf0, 0x82, 0x97, 0x49, 0xba}, 0xc3c53b52f292e3bcULL},
      {BcnFormat::BC7, 3, {0x98, 0x1f, 0xc2, 0x2a, 0x33, 0xd6, 0xbf, 0xa6, 0x26, 0xd1, 0x8b, 0xfc, 0x68, 0xac, 0x33, 0x0c}, 0xe9275c7261822153ULL},
      {BcnFormat::BC7, 4, {0x70, 0xb0, 0x48, 0xa9, 0x6a, 0xba, 0x89, 0x1c, 0xd2, 0x8a, 0xa0, 0xf0, 0x44, 0xb7, 0x9d, 0xa6}, 0x74393b5a4d510351ULL},
      {BcnFormat::BC7, 5, {0xa0, 0x62, 0x88, 0x30, 0x24, 0x1d, 0x93, 0xd9, 0x60, 0x45, 0x0c, 0x11, 0xff, 0x8d, 0xb2, 0xbd}, 0x53909b351956a47eULL},
      {BcnFormat::BC7, 6, {0xc0, 0x07, 0x4e, 0x7e, 0xe8, 0xe2, 0x7b, 0xfc, 0xd3, 0x6a, 0xd0, 0xbc, 0xab, 0xd3, 0xc7, 0x9f}, 0xa7b90320d89c4acdULL},
      {BcnFormat::BC7, 7, {0x80, 0x10, 0x1c, 0x99, 0x70, 0xd7, 0x83, 0xf8, 0xac, 0x80, 0xf9, 0x0e, 0xa1, 0x70, 0x94, 0xe3}, 0x61d9ed02172ed16cULL},
      {BcnFormat::BC6H, 0, {0x00, 0xbf, 0x10, 0x51, 0xe8, 0xc3, 0xb2, 0xed, 0xd3, 0x4b, 0x42, 0x69, 0x22, 0x01, 0x83, 0xfc}, 0x15fb4d3bb77edca5ULL},
      {BcnFormat::BC6H, 1, {0xa1, 0x20, 0xa7, 0xc8, 0x81, 0xe8, 0xe0, 0x93, 0xc0, 0x22, 0x7f, 0xd0, 0x02, 0xd1, 0xb0, 0x7e}, 0xee3c82f05bf4c656ULL},
      {BcnFormat::BC6H, 2, {0x42, 0x4c, 0x5a, 0xf8, 0x9c, 0x58, 0xe4, 0x94, 0x22, 0xb0, 0x26, 0xe7, 0x54, 0x2c, 0x63, 0x03}, 0xc6de5a319615c6fdULL},
      {BcnFormat::BC6H, 6, {0xc6, 0xc1, 0x9c, 0xe8, 0xef, 0x6f, 0x9e, 0x64, 0xe4, 0x42, 0xc4, 0xbf, 0xc2, 0x6e, 0x42, 0x88}, 0x84cc4da0e20ecde5ULL},
      {BcnFormat::BC6H, 10, {0xaa, 0xc7, 0x4b, 0x7f, 0x7b, 0x19, 0xbe, 0xa6, 0x2b, 0xd5, 0xfa, 0xc4, 0xf1, 0x12, 0x86, 0x3e}, 0xf48edf6471812025ULL},
      {BcnFormat::BC6H, 14, {0x2e, 0x08, 0xe5, 0x65, 0xc1, 0x75, 0x2c, 0x6e, 0x39, 0xd6, 0x44, 0xe6, 0x87, 0x03, 0xc4, 0x31}, 0xd5d5cb5e763f3fccULL},
      {BcnFormat::BC6H, 18, {0x92, 0x8b, 0xcf, 0x1a, 0x55, 0x39, 0x32, 0x66, 0xba, 0x0e, 0x13, 0x6e, 0xce, 0x7a, 0xa5, 0x8d}, 0x81324b14c9e5831aULL},
      {BcnFormat::BC6H, 22, {0x36, 0x6f, 0x3a, 0xd1, 0x27, 0x57, 0xf5, 0x7c, 0x72, 0xc3, 0x69, 0x7f, 0x98, 0x33, 0x0d, 0x9a}, 0x1a10f392a639027dULL},
      {BcnFormat::BC6H, 26, {0x5a, 0x15, 0x42, 0x68, 0x43, 0xe7, 0xe2, 0xf4, 0x6a, 0x50, 0x00, 0x1b, 0x90, 0x00, 0x3a, 0x41}, 0x84cc4da0e20ecde5ULL},
      {BcnFormat::BC6H, 30, {0x9e, 0xc8, 0x89, 0x0e, 0xf5, 0x3a, 0x85, 0x58, 0xc2, 0xc8, 0x1f, 0xb4, 0x06, 0x27, 0x4d, 0xcc}, 0x353fc4476c34532dULL},
      {BcnFormat::BC6H, 3, {0xe3, 0x9b, 0x1f, 0xe4, 0x8a, 0xf3, 0x40, 0x72, 0x2a, 0x74, 0xb1, 0x10, 0x17, 0x91, 0x9a, 0x8c}, 0xa48c7d47f9d11d4cULL},
      {BcnFormat::BC6H, 7, {0x07, 0x0b, 0x09, 0xd8, 0xdd, 0x06, 0x95, 0x57, 0x8c, 0x8f, 0xee, 0xf0, 0xcb, 0x0c, 0x95, 0xc4}, 0xe2752901f6078c0bULL},
      {BcnFormat::BC6H, 11, {0x6b, 0x44, 0xa8, 0x5b, 0x7e, 0x67, 0x12, 0xee, 0x34, 0x29, 0x8d, 0x69, 0x8e, 0x88, 0x47, 0x08}, 0xac9fd5063abc88baULL},
      {BcnFormat::BC6H, 15, {0xaf, 0x24, 0x47, 0x51, 0x8a, 0xda, 0xf4, 0xbb, 0x0a, 0x14, 0xb2, 0xed, 0xdd, 0x5d, 0xfc, 0xc5}, 0xbf27e1c496061fe5ULL},
  };
  for (const BlockVector& v : vectors) {
    uint8_t out[64] = {};
    bool ok = bcn_decode_block(v.format, v.block, out);
    check(ok, v.format == BcnFormat::BC7 ? "BC7 mode block decode"
                                         : "BC6H mode block decode");
    check(fnv1a64(out, 64) == v.digest,
          v.format == BcnFormat::BC7 ? "BC7 mode output matches reference"
                                     : "BC6H mode output matches reference");
    if (v.format == BcnFormat::BC6H) {
      bool opaque = true;
      for (int i = 0; i < 16; ++i) {
        if (out[i * 4 + 3] != 255) opaque = false;
      }
      check(opaque, "BC6H output alpha is opaque");
    }
  }

  // BC6H explicit 10-bit endpoints: known non-saturated colors and index mix.
  const uint8_t bc6h_explicit[16] = {
      0x03, 0x30, 0x60, 0x00, 0x02, 0x16, 0x38, 0x20,
      0xf1, 0xf0, 0xf0, 0xf0, 0xf0, 0xf0, 0xf0, 0xf0};
  check(bcn_decode_block(BcnFormat::BC6H, bc6h_explicit, rgba),
        "BC6H explicit endpoints decode");
  check(pixel_is(rgba, 0, 26, 0, 2, 255), "BC6H explicit endpoint color");
  check(pixel_is(rgba, 1, 255, 101, 255, 255),
        "BC6H explicit interpolated color");
  check(pixel_is(rgba, 15, 255, 101, 255, 255),
        "BC6H explicit last pixel");

  // Reserved modes: BC6H reserved mode outputs black/opaque; BC7 mode 8 is
  // transparent black.
  uint8_t bc6h_reserved[16] = {0x13};
  check(bcn_decode_block(BcnFormat::BC6H, bc6h_reserved, rgba),
        "BC6H reserved mode decodes");
  bool reserved_ok = true;
  for (int i = 0; i < 16; ++i) {
    if (!pixel_is(rgba, i, 0, 0, 0, 255)) reserved_ok = false;
  }
  check(reserved_ok, "BC6H reserved mode is black with A=255");
  uint8_t bc7_reserved[16] = {};
  check(bcn_decode_block(BcnFormat::BC7, bc7_reserved, rgba),
        "BC7 reserved mode decodes");
  bool transparent_ok = true;
  for (int i = 0; i < 16; ++i) {
    if (!pixel_is(rgba, i, 0, 0, 0, 0)) transparent_ok = false;
  }
  check(transparent_ok, "BC7 reserved mode is transparent black");

  uint8_t untouched[4] = {1, 2, 3, 4};
  check(!bcn_decode_block(static_cast<BcnFormat>(99), bc7_reserved, untouched),
        "unknown format returns false");
  check(untouched[0] == 1 && untouched[3] == 4,
        "unsupported decode does not write output");
  check(!bcn_decode_block(BcnFormat::BC1, nullptr, rgba),
        "null block rejected");

  // Image decode: 5x3 BC1 image (2x1 blocks), edge clipped.
  std::vector<uint8_t> img_src(16, 0);
  // Block 0: solid red (color0=red,color1=blue, all indices 0) -> red.
  put16(img_src.data(), 0xF800);
  put16(img_src.data() + 2, 0x001F);
  // Block 1: color0=white, color1=black, all indices 1 -> black.
  put16(img_src.data() + 8, 0xFFFF);
  put16(img_src.data() + 10, 0x0000);
  std::memset(img_src.data() + 12, 0x55, 4); // indices 01 01 01 01 = 0x55
  std::vector<uint8_t> img_out(5 * 3 * 4, 0);
  check(bcn_decode_image(BcnFormat::BC1, img_src.data(), img_src.size(), 5, 3,
                         img_out.data(), img_out.size()),
        "image decode 5x3 BC1");
  check(pixel_is(img_out.data(), 0, 255, 0, 0, 255), "image pixel (0,0) red");
  check(pixel_is(img_out.data(), 3, 255, 0, 0, 255), "image pixel (3,0) red");
  check(pixel_is(img_out.data(), 4, 0, 0, 0, 255), "image pixel (4,0) black");
  check(pixel_is(img_out.data(), 14, 0, 0, 0, 255),
        "image pixel (4,2) black edge");
  check(!bcn_decode_image(BcnFormat::BC1, img_src.data(), 15, 5, 3,
                          img_out.data(), img_out.size()),
        "image decode rejects short source");
  std::vector<uint8_t> img_small(4, 0);
  check(!bcn_decode_image(BcnFormat::BC1, img_src.data(), img_src.size(), 5, 3,
                          img_small.data(), img_small.size()),
        "image decode rejects short output");
  check(!bcn_decode_image(static_cast<BcnFormat>(99), img_src.data(),
                          img_src.size(), 4, 4, img_out.data(),
                          img_out.size()),
        "image decode rejects unsupported format");

  // BC7 image decode with edge clipping and exact block pixel mapping.
  std::vector<uint8_t> bc7_img(5 * 3 * 4, 0);
  uint8_t bc7_a[16] = {};
  uint8_t bc7_b[16] = {};
  std::memcpy(bc7_a, vectors[6].block, 16);  // BC7 mode 6
  std::memcpy(bc7_b, vectors[7].block, 16);  // BC7 mode 7
  std::vector<uint8_t> bc7_src;
  bc7_src.insert(bc7_src.end(), bc7_a, bc7_a + 16);
  bc7_src.insert(bc7_src.end(), bc7_b, bc7_b + 16);
  uint8_t block_a[64] = {};
  uint8_t block_b[64] = {};
  bcn_decode_block(BcnFormat::BC7, bc7_a, block_a);
  bcn_decode_block(BcnFormat::BC7, bc7_b, block_b);
  check(bcn_decode_image(BcnFormat::BC7, bc7_src.data(), bc7_src.size(), 5,
                         3, bc7_img.data(), bc7_img.size()),
        "image decode 5x3 BC7");
  check(std::memcmp(bc7_img.data(), block_a, 12) == 0,
        "BC7 image first row from block A");
  check(std::memcmp(bc7_img.data() + 3 * 4, block_a + 3 * 4, 4) == 0 &&
            std::memcmp(bc7_img.data() + 0 * 5 * 4 + 4 * 4,
                        block_b + 0 * 4, 4) == 0 &&
            std::memcmp(bc7_img.data() + 1 * 5 * 4 + 4 * 4,
                        block_b + 4 * 4, 4) == 0 &&
            std::memcmp(bc7_img.data() + 2 * 5 * 4 + 4 * 4,
                        block_b + 8 * 4, 4) == 0,
        "BC7 image edge-clipped pixels map correctly");

  // BC6H image decode single block plus short-buffer errors.
  std::vector<uint8_t> bc6h_img(4 * 4 * 4, 0);
  check(bcn_decode_image(BcnFormat::BC6H, bc6h_explicit, 16, 4, 4,
                         bc6h_img.data(), bc6h_img.size()),
        "image decode 4x4 BC6H");
  check(pixel_is(bc6h_img.data(), 0, 26, 0, 2, 255) &&
            pixel_is(bc6h_img.data(), 15, 255, 101, 255, 255),
        "BC6H image pixels match block decode");
  check(!bcn_decode_image(BcnFormat::BC7, bc7_src.data(), 31, 5, 3,
                          bc7_img.data(), bc7_img.size()),
        "BC7 image rejects short source");
  check(!bcn_decode_image(BcnFormat::BC6H, bc6h_explicit, 15, 4, 4,
                          bc6h_img.data(), bc6h_img.size()),
        "BC6H image rejects short source");

  if (failures != 0) {
    std::fprintf(stderr, "bcn_decode_check failed: %d of %d checks\n",
                 failures, checks);
    return 1;
  }
  std::printf("bcn_decode_check ok: %d checks\n", checks);
  return 0;
}
