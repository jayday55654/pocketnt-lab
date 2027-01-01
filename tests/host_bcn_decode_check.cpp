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
  check(bcn_block_bytes(BcnFormat::BC7) == 16, "block bytes BC7");
  check(std::strcmp(bcn_format_name(BcnFormat::BC3), "BC3") == 0,
        "format name BC3");
  check(bcn_supported(BcnFormat::BC1) && bcn_supported(BcnFormat::BC5),
        "BC1-BC5 supported");
  check(!bcn_supported(BcnFormat::BC6H) && !bcn_supported(BcnFormat::BC7),
        "BC6H/BC7 not supported yet");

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

  // BC6H/BC7 unsupported: returns false, output untouched.
  uint8_t untouched[4] = {1, 2, 3, 4};
  uint8_t block16[16] = {};
  check(!bcn_decode_block(BcnFormat::BC6H, block16, untouched),
        "BC6H returns false");
  check(!bcn_decode_block(BcnFormat::BC7, block16, untouched),
        "BC7 returns false");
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
  check(!bcn_decode_image(BcnFormat::BC7, img_src.data(), img_src.size(), 4, 4,
                          img_out.data(), img_out.size()),
        "image decode rejects unsupported format");

  if (failures != 0) {
    std::fprintf(stderr, "bcn_decode_check failed: %d of %d checks\n",
                 failures, checks);
    return 1;
  }
  std::printf("bcn_decode_check ok: %d checks\n", checks);
  return 0;
}
