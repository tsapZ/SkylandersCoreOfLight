#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace coreoflight {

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
  // Leave room above for the selected game's details, even with handheld zoom.
  const float max_h = std::min(246 * u, bottom - 256 * u);
  const float card_w = std::max(0.0f, std::min(room / float(count), max_h / 1.5f));
  const float card_h = card_w * 1.5f;
  const float total = card_w * float(count) + gap * float(count - 1);
  return {(width - total) * 0.5f, bottom - card_h, card_w, card_h, gap, 10 * u};
}

// The same time to settle at 30 or 120 frames per second, even if focus changes mid-lift.
inline float CardLift(float current, bool focused, float seconds, bool animate) {
  const float target = focused ? 1.0f : 0.0f;
  if (!animate) return target;
  return target + (current - target) * std::exp(-16.0f * seconds);
}

}  // namespace coreoflight
