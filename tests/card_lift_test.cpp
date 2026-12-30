#include "card_lift.h"

#include <cmath>
#include <cstdio>

int main() {
  using coreoflight::CardLift;
  const float raised = CardLift(0.0f, true, 0.05f, true);
  const float reversed = CardLift(raised, false, 0.01f, true);
  if (raised <= 0.0f || raised >= 1.0f || reversed <= 0.0f || reversed >= raised) {
    std::fputs("Card lift must move toward its target without jumping past it.\n", stderr);
    return 1;
  }
  if (std::abs(CardLift(raised, true, 0.05f, true) - CardLift(0.0f, true, 0.1f, true)) > 0.0001f) {
    std::fputs("Card lift must be independent of frame rate.\n", stderr);
    return 1;
  }
  if (CardLift(0.0f, true, 0.0f, false) != 1.0f || CardLift(1.0f, false, 0.0f, false) != 0.0f) {
    std::fputs("Card lift must snap to its target when animations are disabled.\n", stderr);
    return 1;
  }
  return 0;
}
