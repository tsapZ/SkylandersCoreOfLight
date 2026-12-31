#include "card_lift.h"

#include <cmath>
#include <cstdio>

int main() {
  using coreoflight::CardLift;
  CardLift eased;
  const float first = eased.Advance(true, 0.02f, true);
  const float second = eased.Advance(true, 0.02f, true);
  const float at_200_ms = eased.Advance(true, 0.16f, true);
  const float at_220_ms = eased.Advance(true, 0.02f, true);
  const float at_250_ms = eased.Advance(true, 0.03f, true);
  if (second - first <= first || at_220_ms - at_200_ms >= second - first ||
      at_200_ms >= 0.98f || at_250_ms < 0.98f || at_250_ms > 1.0f) {
    std::fputs("Card lift must ease in and out and reach 98% between 200 and 250 ms.\n", stderr);
    return 1;
  }
  CardLift one_step;
  if (std::abs(at_250_ms - one_step.Advance(true, 0.25f, true)) > 0.0001f) {
    std::fputs("Card lift must be independent of frame rate.\n", stderr);
    return 1;
  }
  CardLift reversing;
  const float raised = reversing.Advance(true, 0.04f, true);
  CardLift continuing = reversing;
  const float after_switch = reversing.Advance(false, 0.0001f, true);
  const float without_switch = continuing.Advance(true, 0.0001f, true);
  const float returning = reversing.Advance(false, 0.08f, true);
  if (after_switch <= raised || std::abs(after_switch - without_switch) > 0.00001f ||
      returning >= raised || returning <= 0.0f) {
    std::fputs("Reversing must preserve momentum and smoothly return toward rest.\n", stderr);
    return 1;
  }
  if (reversing.Advance(true, 0.0f, false) != 1.0f || reversing.Advance(true, 0.05f, true) != 1.0f ||
      reversing.Advance(false, 0.0f, false) != 0.0f) {
    std::fputs("Disabling animations must snap to the target and clear velocity.\n", stderr);
    return 1;
  }
  return 0;
}
