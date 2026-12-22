#pragma once

// How often the launcher draws. It used to draw with every refresh of the screen for as long as it was open, 144 times a
// second on a 144 Hz laptop, and with no limit at all while other windows covered it (Present doesn't wait then): a
// player says a laptop with graphics in the processor gets warmer from the open launcher (Discord, 2026-12-22).

#include <chrono>
#include <thread>

#include "imgui.h"

#ifdef _WIN32
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace coreoflight {

// The shortest time from one frame to the next, in ms. Each is a little below a whole number of refreshes, so the wait for
// the screen still sets the pace: 12 leaves a 60 Hz screen alone and halves a 120 or 144 Hz one, 30 gives about 30 a second.
constexpr int FrameTimeMs(bool in_front, double seconds_since_input) {
  if (!in_front) return 50;
  return seconds_since_input < 5.0 ? 12 : 30;
}
static_assert(FrameTimeMs(true, 0.0) < 16 && FrameTimeMs(true, 60.0) < 33 && FrameTimeMs(false, 0.0) == 50);

// A key, a controller's button or stick (pad_state.h hands them to ImGui as keys) or the mouse, in the frame just drawn.
inline bool InputThisFrame() {
  const ImGuiIO& io = ImGui::GetIO();
  if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f || io.MouseWheel != 0.0f || ImGui::IsAnyMouseDown()) return true;
  for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; ++key) {
    if (ImGui::IsKeyDown(ImGuiKey(key))) return true;
  }
  return false;
}

class FramePace {
 public:
  using Clock = std::chrono::steady_clock;

  // After each frame. `input`: a key, a button or the mouse was used in it.
  void Wait(bool in_front, bool input) {
    const Clock::time_point now = Clock::now();
    if (input) last_input_ = now;
    const std::chrono::duration<double> quiet = now - last_input_;
    const Clock::time_point next = last_frame_ + std::chrono::milliseconds(FrameTimeMs(in_front, quiet.count()));
    if (next > now) SleepFor(next - now);
    last_frame_ = Clock::now();
  }

#ifdef _WIN32
  ~FramePace() {
    if (timer_) CloseHandle(timer_);
  }
#endif

 private:
  void SleepFor(Clock::duration time) {
#ifdef _WIN32
    // Sleep alone wakes up to 15 ms late; the exact timer is there since Windows 10 1803.
    if (!timer_tried_) {
      timer_tried_ = true;
      timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    }
    LARGE_INTEGER due;
    due.QuadPart = -(std::chrono::duration_cast<std::chrono::nanoseconds>(time).count() / 100);
    if (timer_ && due.QuadPart < 0 && SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE)) {
      WaitForSingleObject(timer_, 100);
      return;
    }
#endif
    std::this_thread::sleep_for(time);
  }

  Clock::time_point last_frame_{};
  Clock::time_point last_input_ = Clock::now();
#ifdef _WIN32
  HANDLE timer_ = nullptr;
  bool timer_tried_ = false;
#endif
};

}  // namespace coreoflight
