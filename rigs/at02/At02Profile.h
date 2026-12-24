#pragma once
#include <cstddef>
#include <cstdint>

// Scripted water-level profile for the AT02 rig: one reading per 100 ms step.
// Pure data, no FreeRTOS, so it can also be checked off-target.

struct ProfileStep {
  int32_t levelMm;
  bool valid;
};

// A faulty reading reports full scale. If AT02 ever trusted it, it would see both
// a huge rise and a danger level, so a false Confirmed would show up at once.
const int32_t kInvalidLevelMm = 3000;

class ProfileBuilder {
 public:
  ProfileBuilder(ProfileStep* out, size_t capacity) : out_(out), capacity_(capacity) {}

  int32_t level() const { return level_; }
  size_t size() const { return size_; }
  bool overflowed() const { return overflowed_; }

  void holdAt(int32_t levelMm, size_t steps) {
    level_ = levelMm;
    for (size_t i = 0; i < steps; ++i) add(level_, true);
  }
  void hold(size_t steps) { holdAt(level_, steps); }
  void ramp(int32_t stepMm, size_t steps) {
    for (size_t i = 0; i < steps; ++i) {
      level_ += stepMm;
      add(level_, true);
    }
  }
  // Rises by stepMm until the level is at or above targetMm, then extraSteps more.
  void rampPast(int32_t stepMm, int32_t targetMm, size_t extraSteps) {
    while (level_ < targetMm && !overflowed_) ramp(stepMm, 1);
    ramp(stepMm, extraSteps);
  }
  // Falls by stepMm per step, stopping exactly at targetMm.
  void fallTo(int32_t stepMm, int32_t targetMm) {
    while (level_ > targetMm && !overflowed_) {
      level_ = level_ - stepMm > targetMm ? level_ - stepMm : targetMm;
      add(level_, true);
    }
  }
  void invalid(size_t steps) {
    for (size_t i = 0; i < steps; ++i) add(kInvalidLevelMm, false);
  }

 private:
  void add(int32_t levelMm, bool valid) {
    if (size_ >= capacity_) {
      overflowed_ = true;
      return;
    }
    out_[size_].levelMm = levelMm;
    out_[size_].valid = valid;
    ++size_;
  }

  ProfileStep* const out_;
  const size_t capacity_;
  size_t size_ = 0;
  int32_t level_ = 0;
  bool overflowed_ = false;
};

// Writes the profile into out and returns its length, or 0 if it did not fit.
inline size_t buildAt02Profile(ProfileStep* out, size_t capacity) {
  ProfileBuilder b(out, capacity);
  b.holdAt(1000, 20);         // 1. steady 100 cm for 2 s: no event
  b.ramp(19, 10);             // 2. +1.9 cm/step = 5.7 cm per 300 ms: no event
  b.hold(10);                 // 3. hold 1 s, then
  b.ramp(20, 10);             //    +2.0 cm/step = exactly 6.0 cm per 300 ms: one Confirmed (rise)
  b.hold(20);                 // 4. hold 2 s: one Cleared
  b.invalid(2);               // 5. two faulty readings, then
  b.holdAt(b.level() + 200, 20);  //  steady 20 cm higher: no event
  b.rampPast(19, 2500, 2);    // 6. +1.9 cm/step past 250 cm: one Confirmed (level)
  b.fallTo(50, 1500);         // 7. fall to 150 cm
  b.hold(20);                 //    and hold 2 s: one Cleared
  return b.overflowed() ? 0 : b.size();
}
