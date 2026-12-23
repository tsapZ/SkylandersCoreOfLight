#pragma once

// The launcher's own pictures inside the Linux program (textures.cpp LoadUiTexture): CMake makes the table from
// coreoflight.rc, which puts the same files into the Windows program.

namespace coreoflight {

struct UiPicture {
  int id;  // kUiCardBase ... in textures.h; 0 ends the table
  const unsigned char* begin;
  const unsigned char* end;
};
extern const UiPicture kUiPictures[];

}  // namespace coreoflight
