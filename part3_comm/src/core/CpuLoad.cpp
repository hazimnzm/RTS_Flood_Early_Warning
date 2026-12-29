#include "core/CpuLoad.h"

#include <esp_attr.h>

#include "core/Clock.h"

namespace {
// Written after every burn so the loop result is observable.
volatile uint32_t gSink = 0x2545F491u;

const uint32_t kCalibrationIterations = 100000;
const int kCalibrationRuns = 3;
}  // namespace

// In IRAM so its speed does not depend on flash-cache hits.
void IRAM_ATTR burnIterations(uint32_t n) {
  uint32_t x = gSink | 1u;
  for (uint32_t i = 0; i < n; ++i) {
    // xorshift32: each step depends on the previous one, so it cannot be folded
    // into a closed form or skipped.
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    __asm__ volatile("" : "+r"(x));  // stop the compiler reasoning about x
  }
  gSink = x;
}

uint32_t measureIterationsPerMs() {
  burnIterations(kCalibrationIterations / 10);  // warm-up

  // Keep the fastest run: interrupts can only make a run slower, never faster.
  uint64_t bestUs = UINT64_MAX;
  for (int run = 0; run < kCalibrationRuns; ++run) {
    const uint64_t startUs = nowUs();
    burnIterations(kCalibrationIterations);
    const uint64_t elapsedUs = nowUs() - startUs;
    if (elapsedUs < bestUs) {
      bestUs = elapsedUs;
    }
  }
  if (bestUs == 0) {
    return kCalibrationIterations;
  }
  return static_cast<uint32_t>(static_cast<uint64_t>(kCalibrationIterations) * 1000 / bestUs);
}
