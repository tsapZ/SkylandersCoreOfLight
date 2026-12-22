#include "ds3_banner.h"

#include <algorithm>
#include <cstring>

namespace coreoflight {
namespace {

constexpr size_t kMostScene = 4u << 20;  // the games' scenes are 0.2 to 0.3 MB
constexpr int kWidth = 256, kHeight = 128;

uint32_t Le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint8_t Clamp8(int v) { return uint8_t(std::clamp(v, 0, 255)); }

// Nintendo's LZ11; empty when the data ends early or points outside what is there.
std::vector<uint8_t> Lz11(const uint8_t* p, size_t n) {
  if (n < 4 || p[0] != 0x11) return {};
  const size_t size = Le32(p) >> 8;
  if (!size || size > kMostScene) return {};
  std::vector<uint8_t> out;
  out.reserve(size);
  size_t i = 4;
  while (out.size() < size) {
    if (i >= n) return {};
    const uint8_t flags = p[i++];
    for (int bit = 7; bit >= 0 && out.size() < size; --bit) {
      if (!(flags >> bit & 1)) {
        if (i >= n) return {};
        out.push_back(p[i++]);
        continue;
      }
      if (i >= n) return {};
      const int kind = p[i] >> 4;
      const size_t bytes = kind == 0 ? 3 : kind == 1 ? 4 : 2;
      if (i + bytes > n) return {};
      size_t length = 0;
      if (kind == 0) {
        length = (size_t(p[i] & 15) << 4 | p[i + 1] >> 4) + 0x11;
      } else if (kind == 1) {
        length = (size_t(p[i] & 15) << 12 | size_t(p[i + 1]) << 4 | p[i + 2] >> 4) + 0x111;
      } else {
        length = size_t(kind) + 1;
      }
      const size_t back = (size_t(p[i + bytes - 2] & 15) << 8 | p[i + bytes - 1]) + 1;
      i += bytes;
      if (back > out.size()) return {};
      for (size_t k = 0; k < length && out.size() < size; ++k) out.push_back(out[out.size() - back]);
    }
  }
  return out;
}

// One 4x4 block of ETC1 (its 8 bytes back to front, as the 3DS stores them) into `rgba` at x, y.
void Etc1Block(const uint8_t* p, uint8_t* rgba, int x0, int y0) {
  static constexpr int kSteps[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
  const uint32_t lo = Le32(p), hi = Le32(p + 4);
  const bool flip = hi & 1, diff = hi >> 1 & 1;
  int base[2][3];
  for (int c = 0; c < 3; ++c) {
    if (diff) {
      const int s = 27 - 8 * c, first = int(hi >> s & 31);
      int step = int(hi >> (s - 3) & 7);
      if (step > 3) step -= 8;
      const int second = (first + step) & 31;
      base[0][c] = first << 3 | first >> 2;
      base[1][c] = second << 3 | second >> 2;
    } else {
      const int s = 28 - 8 * c;
      base[0][c] = int(hi >> s & 15) * 17;
      base[1][c] = int(hi >> (s - 4) & 15) * 17;
    }
  }
  const int* steps[2] = {kSteps[hi >> 5 & 7], kSteps[hi >> 2 & 7]};
  for (int x = 0; x < 4; ++x) {
    for (int y = 0; y < 4; ++y) {
      const int k = x * 4 + y, part = (flip ? y : x) >= 2 ? 1 : 0;
      const int step = steps[part][lo >> k & 1] * ((lo >> (k + 16) & 1) ? -1 : 1);
      uint8_t* out = rgba + (size_t(y0 + y) * kWidth + size_t(x0 + x)) * 4;
      for (int c = 0; c < 3; ++c) out[c] = Clamp8(base[part][c] + step);
      out[3] = 255;
    }
  }
}

std::vector<uint8_t> FromEtc1(const uint8_t* p) {
  std::vector<uint8_t> rgba(size_t(kWidth) * kHeight * 4);
  for (int ty = 0; ty < kHeight; ty += 8) {
    for (int tx = 0; tx < kWidth; tx += 8) {
      for (int b = 0; b < 4; ++b, p += 8) Etc1Block(p, rgba.data(), tx + (b & 1) * 4, ty + (b >> 1) * 4);
    }
  }
  return rgba;
}

std::vector<uint8_t> From565(const uint8_t* p) {
  std::vector<uint8_t> rgba(size_t(kWidth) * kHeight * 4);
  for (int i = 0; i < kWidth * kHeight; ++i, p += 2) {
    const int tile = i / 64, w = i % 64;
    const int x = tile % (kWidth / 8) * 8 + ((w & 1) | ((w >> 1) & 2) | ((w >> 2) & 4));
    const int y = tile / (kWidth / 8) * 8 + (((w >> 1) & 1) | ((w >> 2) & 2) | ((w >> 3) & 4));
    const unsigned v = p[0] | unsigned(p[1]) << 8, r = v >> 11, g = v >> 5 & 63, b = v & 31;
    uint8_t* out = &rgba[(size_t(y) * kWidth + size_t(x)) * 4];
    out[0] = uint8_t(r << 3 | r >> 2);
    out[1] = uint8_t(g << 2 | g >> 4);
    out[2] = uint8_t(b << 3 | b >> 2);
    out[3] = 255;
  }
  return rgba;
}

}  // namespace

Ds3Logo Ds3BannerLogo(const std::vector<uint8_t>& banner) {
  if (banner.size() < 0x88 || std::memcmp(banner.data(), "CBMD", 4) != 0) return {};
  const size_t at = Le32(&banner[8]);  // the scene for every language; the logo is the same in all of them
  if (at >= banner.size()) return {};
  const std::vector<uint8_t> scene = Lz11(&banner[at], banner.size() - at);
  // A texture: "TXOB", then words; 5 its height, 6 its width, 12 its format, 16 its size, 17 its data's place, counted
  // from that word.
  constexpr size_t kHead = 18 * 4;
  for (size_t i = 0; i + kHead <= scene.size(); i += 4) {
    if (std::memcmp(&scene[i], "TXOB", 4) != 0) continue;
    auto word = [&](size_t k) { return Le32(&scene[i + 4 * k]); };
    if (word(5) != uint32_t(kHeight) || word(6) != uint32_t(kWidth)) continue;
    const uint32_t format = word(12);
    const size_t need = size_t(kWidth) * kHeight * (format == 3 ? 2 : 1) / (format == 12 ? 2 : 1);
    const size_t data = i + 4 * 17 + size_t(word(17));
    if ((format != 3 && format != 12) || word(16) < need || data > scene.size() || scene.size() - data < need) continue;
    return {kWidth, kHeight, format == 3 ? From565(&scene[data]) : FromEtc1(&scene[data])};
  }
  return {};
}

}  // namespace coreoflight
