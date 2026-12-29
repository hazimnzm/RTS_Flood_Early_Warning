#pragma once

#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "core/ITask.h"
#include "core/SystemTypes.h"

struct WarningControlConfig {
  uint8_t ledPin;
  uint8_t buzzerPin;
  unsigned int toneHz;
  // Synthetic CPU load, from measureIterationsPerMs() (about 1 ms).
  uint32_t loadIterations;
};

// AT03, Warning Control. Event-driven, highest application priority (4),
// 100 ms relative deadline.
// Waits on the flood queue, sets the siren, and sends a timing record to AT04.
// Never prints, and blocks only while waiting for the next event.
class WarningControlTask final : public ITask {
 public:
  static constexpr uint32_t kDeadlineUs = 100000;

  // floodQueue items: FloodEvent. logQueue items: LogRecord.
  WarningControlTask(QueueHandle_t floodQueue, QueueHandle_t logQueue,
                     const WarningControlConfig& config);
  WarningControlTask(const WarningControlTask&) = delete;
  WarningControlTask& operator=(const WarningControlTask&) = delete;

  const char* name() const override;
  UBaseType_t priority() const;
  uint32_t stackSize() const;
  bool start() override;
  TaskHandle_t handle() const;

  // Safe to read from another task (single writer).
  bool sirenOn() const;
  uint32_t logSendFailures() const;  // log records lost (not retried)

 private:
  void run();
  void runJob(const FloodEvent& event);
  void setSiren(bool on);

  const QueueHandle_t floodQueue_;
  const QueueHandle_t logQueue_;
  const WarningControlConfig config_;
  TaskHandle_t handle_ = nullptr;
  volatile bool sirenOn_ = false;
  volatile uint32_t logSendFailures_ = 0;
};
