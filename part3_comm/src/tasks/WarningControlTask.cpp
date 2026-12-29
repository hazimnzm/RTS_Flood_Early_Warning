// PART 3 COPY of AT03. Owner: Member 3 (Shaif). Behaviour is still the Part 2 behaviour.
// TODO: receive MSG_URGENT from urgentQueue, turn the siren on, set recv_done_ms,
//       then pass the message to AT04 for the CSV row.
// TODO: still handle Cleared events from floodQueue without blocking urgentQueue
//       (a FreeRTOS queue set is one option).

#include "tasks/WarningControlTask.h"

#include <Arduino.h>

#include "core/Clock.h"
#include "core/CpuLoad.h"

namespace {
constexpr uint8_t kPwmBits = 10;
constexpr uint32_t kDutyOn = 512;  // 50% of 2^10
#if ESP_ARDUINO_VERSION_MAJOR < 3
constexpr uint8_t kPwmChannel = 0;
#endif
}  // namespace

WarningControlTask::WarningControlTask(QueueHandle_t floodQueue, QueueHandle_t logQueue,
                                       const WarningControlConfig& config)
    : floodQueue_(floodQueue), logQueue_(logQueue), config_(config) {}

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

uint32_t WarningControlTask::logSendFailures() const {
  return logSendFailures_;
}

bool WarningControlTask::start() {
  if (handle_ != nullptr) {
    return true;
  }
  if (floodQueue_ == nullptr || logQueue_ == nullptr) {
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
  FloodEvent event;
  for (;;) {
    // Blocked here, using no CPU, until AT02 sends an event.
    if (xQueueReceive(floodQueue_, &event, portMAX_DELAY) == pdPASS) {
      runJob(event);
    }
  }
}

void WarningControlTask::runJob(const FloodEvent& event) {
  const uint64_t startUs = nowUs();

  burnIterations(config_.loadIterations);
  // The siren latches: only a Cleared event from AT02 turns it off (FR10).
  setSiren(event.type == FloodEventType::Confirmed);

  const uint64_t finishUs = nowUs();  // siren output is set, so the job is complete

  LogRecord record = {};
  record.type = LogType::JobTiming;
  record.task = TaskId::AT03;
  record.jobId = event.eventId;
  record.releaseUs = event.releasedAtUs;
  record.startUs = startUs;
  record.finishUs = finishUs;
  record.deadlineUs = kDeadlineUs;
  record.levelMm = event.levelMm;
  record.riseMm = event.riseMm;
  // Zero wait: a full log queue must never delay a warning.
  if (xQueueSend(logQueue_, &record, 0) != pdPASS) {
    logSendFailures_ = logSendFailures_ + 1;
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
