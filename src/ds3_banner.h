#pragma once
// The game's logo out of a 3DS game's own HOME menu banner (ExeFS file "banner"), read from the player's dump.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace coreoflight {

struct Ds3Logo {
  int width = 0, height = 0;
  std::vector<uint8_t> rgba;  // empty: none found
};
// The banner is a CBMD: one compressed (LZ11) CGFX with the 3D scene's textures. In all five games the logo is its one
// 256x128 texture, RGB565 or ETC1. The bytes come from a file of the player's: every offset and size is checked.
Ds3Logo Ds3BannerLogo(const std::vector<uint8_t>& banner);

}  // namespace coreoflight
