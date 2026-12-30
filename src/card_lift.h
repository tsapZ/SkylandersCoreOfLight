#pragma once

#include <cmath>

namespace coreoflight {

// Advance toward the target by the same amount over the same elapsed time at any frame rate.
inline float CardLift(float current, bool focused, float seconds, bool animate) {
  const float target = focused ? 1.0f : 0.0f;
  if (!animate) return target;
  return target + (current - target) * std::exp(-16.0f * seconds);
}

}  // namespace coreoflight
