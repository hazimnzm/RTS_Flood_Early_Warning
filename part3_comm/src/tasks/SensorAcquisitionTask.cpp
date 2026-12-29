// PART 3 COPY of AT01. Owner: Member 1 (Jaya). Behaviour is still the Part 2 behaviour.
// TODO: replace analogRead with a scripted level array (0-300 cm) indexed by jobId.
// TODO: send TWO MSG_ROUTINE messages (level, sensor status) to pendingQueue per reading.
//       With only one, the link is already sending it when the alert arrives.
// Keep the CPU load unchanged. See part3_config.h.

#include "tasks/SensorAcquisitionTask.h"

#include <Arduino.h>

#include "core/Clock.h"
#include "core/CpuLoad.h"

namespace {
constexpr int kAdcMax = 4095;
constexpr int32_t kMaxLevelMm = 3000;

bool isValidAdcReading(int raw) {
  return raw >= 0 && raw <= kAdcMax;
}

int32_t adcToLevelMm(int raw) {
  if (!isValidAdcReading(raw)) {
    return -1;
  }
  return static_cast<int32_t>(raw) * kMaxLevelMm / kAdcMax;
}
}  // namespace

SensorAcquisitionTask::SensorAcquisitionTask(SharedSensorData& sensorData,
                                             QueueHandle_t logQueue,
                                             const ScheduleEpoch& epoch,
                                             const SensorAcquisitionConfig& config)
    : sensorData_(sensorData), logQueue_(logQueue), epoch_(epoch), config_(config) {}

const char* SensorAcquisitionTask::name() const {
  return "SensorAcquisition";
}

UBaseType_t SensorAcquisitionTask::priority() const {
  return 3;
}

uint32_t SensorAcquisitionTask::stackSize() const {
  return 3072;
}

bool SensorAcquisitionTask::start() {
  if (handle_ != nullptr) {
    return true;
  }
  if (logQueue_ == nullptr) {
    return false;
  }

  pinMode(config_.sensorPin, INPUT);
  const BaseType_t result = xTaskCreate(
      [](void* context) { static_cast<SensorAcquisitionTask*>(context)->run(); },
      name(), stackSize(), this, priority(), &handle_);
  return result == pdPASS;
}

TaskHandle_t SensorAcquisitionTask::handle() const {
  return handle_;
}

uint32_t SensorAcquisitionTask::pushFailures() const {
  return pushFailures_;
}

uint32_t SensorAcquisitionTask::logSendFailures() const {
  return logSendFailures_;
}

void SensorAcquisitionTask::run() {
  const TickType_t periodTicks = pdMS_TO_TICKS(kPeriodUs / 1000);

  delayUntilEpoch(epoch_);
  TickType_t lastWake = epoch_.tick;
  for (uint32_t jobId = 0;; ++jobId) {
    if (jobId > 0) {
      vTaskDelayUntil(&lastWake, periodTicks);
    }
    runJob(jobId);
  }
}

void SensorAcquisitionTask::runJob(uint32_t jobId) {
  const uint64_t releaseUs = scheduledReleaseUs(epoch_, jobId, kPeriodUs);
  const uint64_t startUs = nowUs();
  const int raw = analogRead(config_.sensorPin);
  const uint64_t sampledAtUs = nowUs();
  const bool valid = isValidAdcReading(raw);
  const int32_t levelMm = adcToLevelMm(raw);

  burnIterations(config_.loadIterations);

  SensorReading reading = {};
  reading.sampleId = jobId;
  reading.sampledAtUs = sampledAtUs;
  reading.levelMm = levelMm;
  reading.valid = valid;
  const bool pushed = sensorData_.push(reading);
  if (!pushed) {
    pushFailures_ = pushFailures_ + 1;
  }

  const uint64_t finishUs = nowUs();
  LogRecord record = {};
  record.type = LogType::JobTiming;
  record.task = TaskId::AT01;
  record.jobId = jobId;
  record.releaseUs = releaseUs;
  record.startUs = startUs;
  record.finishUs = finishUs;
  record.deadlineUs = kDeadlineUs;
  record.levelMm = levelMm;
  sendLog(record);

  if (!valid || !pushed) {
    record.type = LogType::SensorFault;
    sendLog(record);
  }
}

void SensorAcquisitionTask::sendLog(const LogRecord& record) {
  if (xQueueSend(logQueue_, &record, 0) != pdPASS) {
    logSendFailures_ = logSendFailures_ + 1;
  }
}