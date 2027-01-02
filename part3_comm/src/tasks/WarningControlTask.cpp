// AT03, Warning Control (Part 3). Owner: Member 3 (Sanchay).
// LinkTask -> urgentQueue -> AT03 (siren) -> routineQueue -> AT04 (log).

#include "tasks/WarningControlTask.h"

#include <Arduino.h>

#include "core/CpuLoad.h"
#include "part3_config.h"

namespace {
constexpr uint8_t kPwmBits = 10;
constexpr uint32_t kDutyOn = 512;  // 50% of 2^10
#if ESP_ARDUINO_VERSION_MAJOR < 3
constexpr uint8_t kPwmChannel = 0;
#endif
}  // namespace

WarningControlTask::WarningControlTask(const WarningControlConfig& config) : config_(config) {}

const char* WarningControlTask::name() const {
  return "WarningControl";
}

UBaseType_t WarningControlTask::priority() const {
  return 4;
}

uint32_t WarningControlTask::stackSize() const {
  return 3072;
}

TaskHandle_t WarningControlTask::handle() const {
  return handle_;
}

bool WarningControlTask::sirenOn() const {
  return sirenOn_;
}

uint32_t WarningControlTask::forwardFailures() const {
  return forwardFailures_;
}

bool WarningControlTask::start() {
  if (handle_ != nullptr) {
    return true;
  }
  if (urgentQueue == nullptr || routineQueue == nullptr) {
    return false;
  }

  pinMode(config_.ledPin, OUTPUT);
  // Drive the buzzer PWM directly. tone() hands the work to a background task,
  // so the siren could sound after our finish timestamp.
#if ESP_ARDUINO_VERSION_MAJOR < 3
  ledcSetup(kPwmChannel, config_.toneHz, kPwmBits);
  ledcAttachPin(config_.buzzerPin, kPwmChannel);
#else
  if (!ledcAttach(config_.buzzerPin, config_.toneHz, kPwmBits)) {
    return false;
  }
#endif
  setSiren(false);

  const BaseType_t result = xTaskCreate(
      [](void* context) { static_cast<WarningControlTask*>(context)->run(); },
      name(), stackSize(), this, priority(), &handle_);
  return result == pdPASS;
}

void WarningControlTask::run() {
  CommMessage message;
  for (;;) {
    // Blocked here, using no CPU, until LinkTask delivers a message.
    if (xQueueReceive(urgentQueue, &message, portMAX_DELAY) == pdPASS) {
      runJob(message);
    }
  }
}

void WarningControlTask::runJob(CommMessage& message) {
  burnIterations(config_.loadIterations);

  // Decide by action, not by type: flood OFF arrives as MSG_ROUTINE.
  // The siren latches: only ACTION_SIREN_OFF turns it off (FR10).
  if (message.action == ACTION_SIREN_ON) {
    setSiren(true);
  } else if (message.action == ACTION_SIREN_OFF) {
    setSiren(false);
  }

  message.recv_done_ms = getClockMs();  // siren output is set, so the job is complete

  // Zero wait: a full routineQueue must never delay a warning.
  if (xQueueSend(routineQueue, &message, 0) != pdPASS) {
    forwardFailures_ = forwardFailures_ + 1;
  }
}

void WarningControlTask::setSiren(bool on) {
  digitalWrite(config_.ledPin, on ? HIGH : LOW);
#if ESP_ARDUINO_VERSION_MAJOR < 3
  ledcWrite(kPwmChannel, on ? kDutyOn : 0);
#else
  ledcWrite(config_.buzzerPin, on ? kDutyOn : 0);
#endif
  sirenOn_ = on;
}
