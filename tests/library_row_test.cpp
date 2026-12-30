#include "library_row.h"

#include <cmath>
#include <cstdio>

using namespace coreoflight;

static int failures = 0;
#define CHECK(condition)                                                \
  do {                                                                  \
    if (!(condition)) {                                                 \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

static void CheckLayout(float width, float height, float zoom) {
  const float u = std::min(width / 1280.0f, height / 720.0f) * zoom;
  for (bool shortcuts : {true, false}) {
    const float bottom = height - (shortcuts ? 190 : 106) * u;
    const LibraryRow row = PlaceLibraryRow(width, bottom, u, 6);
    CHECK(row.card_w > 0);
    CHECK(row.left >= 48 * u - 0.01f);
    CHECK(std::abs(row.left + row.CardX(5) + row.card_w - width) < 0.01f);
    CHECK(std::abs(row.card_h - row.card_w * 1.5f) < 0.01f);
    CHECK(std::abs(row.top + row.card_h - bottom) < 0.01f);
    CHECK(row.top >= 256 * u - 0.01f);
    const float x = row.CardX(2);
    CHECK(row.Contains(2, 1, x, row.top - row.lift));
    CHECK(!row.Contains(2, 0, x, row.top - row.lift));
    CHECK(row.Contains(2, 1, x, bottom - 1));
    CHECK(!row.Contains(2, 1, x + row.card_w, row.top));
    CHECK(!row.Contains(2, 1, row.CardX(3), row.top));
  }
}

int main() {
  CheckLayout(1280, 720, 1);
  CheckLayout(800, 600, 1.1f);
  CheckLayout(1280, 720, 1.1f);
  CheckLayout(2560, 1080, 1);
  CheckLayout(720, 1280, 1);
  CHECK(PlaceLibraryRow(1280, 530, 1, 0).card_w == 0);
  const auto wide = LibraryCoverCrop(284.0f / 400, 2.0f / 3);
  CHECK(wide.x > 0 && wide.y == 0);
  CHECK(std::abs((1 - 2 * wide.x) * (284.0f / 400) - 2.0f / 3) < 0.0001f);
  const auto tall = LibraryCoverCrop(0.5f, 2.0f / 3);
  CHECK(tall.x == 0 && tall.y > 0);
  CHECK(std::abs(0.5f / (1 - 2 * tall.y) - 2.0f / 3) < 0.0001f);
  const auto same = LibraryCoverCrop(2.0f / 3, 2.0f / 3);
  CHECK(same.x == 0 && same.y == 0);
  return failures ? 1 : 0;
}
