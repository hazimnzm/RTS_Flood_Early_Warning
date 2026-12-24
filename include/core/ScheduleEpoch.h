#pragma once
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "core/Clock.h"

// One instant expressed in both clocks: a FreeRTOS tick and nowUs().
// Periodic tasks that share an epoch release on exactly the same tick, which is
// the synchronous-release (critical instant) case in our Part 1 prediction.
struct ScheduleEpoch {
  TickType_t tick;
  uint64_t us;
};

inline uint64_t ticksToUs(TickType_t ticks) {
  return static_cast<uint64_t>(ticks) * 1000000ULL / configTICK_RATE_HZ;
}

// Busy-waits for the next tick edge, reads both clocks right after it, then puts the
// epoch leadTicks into the future so every task can be created and blocked before
// the first release. Call once from setup(), before starting the tasks.
inline ScheduleEpoch captureScheduleEpoch(TickType_t leadTicks) {
  for (;;) {
    const TickType_t before = xTaskGetTickCount();
    TickType_t edge = before;
    while (edge == before) {
      edge = xTaskGetTickCount();
    }
    const uint64_t edgeUs = nowUs();
    // If another tick slipped in between the two reads, they are not the same
    // instant: try again.
    if (xTaskGetTickCount() == edge) {
      ScheduleEpoch epoch;
      epoch.tick = edge + leadTicks;
      epoch.us = edgeUs + ticksToUs(leadTicks);
      return epoch;
    }
  }
}

// Scheduled release time of job n of a periodic task. This is the time the job
// SHOULD have been released, not when the task actually woke up.
inline uint64_t scheduledReleaseUs(const ScheduleEpoch& epoch, uint32_t job, uint32_t periodUs) {
  return epoch.us + static_cast<uint64_t>(job) * periodUs;
}

// Blocks until the epoch tick (returns at once if it has already passed).
// Use this for job 0, then vTaskDelayUntil() from epoch.tick for later jobs.
// Do not seed vTaskDelayUntil with a future tick: FreeRTOS treats a "previous wake"
// that is ahead of the tick count as tick-counter overflow and may not delay at all.
inline void delayUntilEpoch(const ScheduleEpoch& epoch) {
  const TickType_t remaining = epoch.tick - xTaskGetTickCount();  // unsigned wrap-safe
  if (remaining != 0 && remaining < portMAX_DELAY / 2) {
    vTaskDelay(remaining);
  }
}
