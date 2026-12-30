#pragma once

#include <algorithm>
#include <cstddef>

namespace coreoflight {

struct CoverCrop {
  float x, y;  // normalized inset from each edge of the image
};

inline CoverCrop LibraryCoverCrop(float image_aspect, float card_aspect) {
  if (image_aspect > card_aspect) return {(1.0f - card_aspect / image_aspect) * 0.5f, 0.0f};
  return {0.0f, (1.0f - image_aspect / card_aspect) * 0.5f};
}

// Home screen geometry in pixels. The hit area includes the raised card and its resting position.
struct LibraryRow {
  float left, top, card_w, card_h, gap, lift;

  float CardX(size_t index) const { return left + float(index) * (card_w + gap); }

  bool Contains(size_t index, float raised, float x, float y) const {
    const float start = CardX(index);
    return x >= start && x < start + card_w && y >= top - lift * raised && y < top + card_h;
  }
};

inline LibraryRow PlaceLibraryRow(float width, float bottom, float u, size_t count) {
  if (!count || u <= 0) return {};
  const float gap = 18 * u;
  const float room = width - 96 * u - float(count - 1) * gap;
  // Keep the area above the cards clear for the background, even with handheld zoom.
  const float max_h = std::min(246 * u, bottom - 256 * u);
  const float card_w = std::max(0.0f, std::min(room / float(count), max_h / 1.5f));
  const float card_h = card_w * 1.5f;
  const float total = card_w * float(count) + gap * float(count - 1);
  return {(width - total) * 0.5f, bottom - card_h, card_w, card_h, gap, 12 * u};
}

}  // namespace coreoflight
