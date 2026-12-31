#pragma once

#include <cmath>

namespace coreoflight {

// A critically damped spring. Keeping velocity lets a new target redirect a moving card
// without jumping or resetting its speed. The exact time step gives the same curve at any FPS.
class CardLift {
 public:
  float Advance(bool focused, float seconds, bool animate) {
    const float target = focused ? 1.0f : 0.0f;
    if (!animate) {
      position_ = target;
      velocity_ = 0.0f;
    } else if (seconds > 0.0f) {
      constexpr float rate = 25.0f;  // Rest to within 2% of the target in about 233 ms.
      const float offset = position_ - target;
      const float slope = velocity_ + rate * offset;
      const float decay = std::exp(-rate * seconds);
      position_ = target + (offset + slope * seconds) * decay;
      velocity_ = (velocity_ - rate * slope * seconds) * decay;
    }
    return position_;
  }

 private:
  float position_ = 0.0f;
  float velocity_ = 0.0f;
};

}  // namespace coreoflight
