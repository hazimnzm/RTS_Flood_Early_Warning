#pragma once

#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "core/ITask.h"

struct CommMessage;  // defined in part3_config.h

struct WarningControlConfig {
  uint8_t ledPin;
  uint8_t buzzerPin;
  unsigned int toneHz;
  // Synthetic CPU load, from measureIterationsPerMs() (about 1 ms).
  uint32_t loadIterations;
};

// AT03, Warning Control. Event-driven, highest application priority (4),
// 100 ms relative deadline.
// Waits on urgentQueue, sets the siren, stamps recv_done_ms, and forwards the
// same message to routineQueue so AT04 can log it.
// Never prints, and blocks only while waiting for the next message.
class WarningControlTask final : public ITask {
 public:
  static constexpr uint32_t kDeadlineUs = 100000;

  // Uses the shared urgentQueue and routineQueue, so create them before start().
  explicit WarningControlTask(const WarningControlConfig& config);
  WarningControlTask(const WarningControlTask&) = delete;
  WarningControlTask& operator=(const WarningControlTask&) = delete;

  const char* name() const override;
  UBaseType_t priority() const;
  uint32_t stackSize() const;
  bool start() override;
  TaskHandle_t handle() const;

  // Safe to read from another task (single writer).
  bool sirenOn() const;
  uint32_t forwardFailures() const;  // messages not passed to AT04 (not retried)

 private:
  void run();
  void runJob(CommMessage& message);
  void setSiren(bool on);

  const WarningControlConfig config_;
  TaskHandle_t handle_ = nullptr;
  volatile bool sirenOn_ = false;
  volatile uint32_t forwardFailures_ = 0;
};
