#include "tasks/SensorAcquisitionTask.h"

#include <cstddef>

#include "core/Clock.h"
#include "core/CpuLoad.h"
#include "part3_config.h"

namespace {
constexpr int kScriptedLevelsCm[] = {20, 20, 20, 20, 250, 250, 250, 250,
                                     20, 20, 20, 20, 20, 20, 20, 20, 20, 20};

int scriptedLevelCm(uint32_t jobId) {
  constexpr size_t kScriptLength = sizeof(kScriptedLevelsCm) / sizeof(kScriptedLevelsCm[0]);
  const size_t index = jobId < kScriptLength ? jobId : kScriptLength - 1;
  return kScriptedLevelsCm[index];
}
}  // namespace

SensorAcquisitionTask::SensorAcquisitionTask(SharedSensorData& sensorData,
                                             const ScheduleEpoch& epoch,
                                             const SensorAcquisitionConfig& config)
    : sensorData_(sensorData), epoch_(epoch), config_(config) {}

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
  if (pendingQueue == nullptr) {
    return false;
  }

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

uint32_t SensorAcquisitionTask::messageSendFailures() const {
  return messageSendFailures_;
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
  const int waterLevelCm = scriptedLevelCm(jobId);
  const int32_t levelMm = waterLevelCm * 10;
  const uint64_t sampledAtUs = nowUs();
  constexpr bool valid = true;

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

  const float generatedAtMs = getClockMs();
  for (int messageIndex = 0; messageIndex < 2; ++messageIndex) {
    CommMessage message = {};
    message.msg_id = allocateMessageId();
    message.type = MSG_ROUTINE;
    message.gen_time_ms = generatedAtMs;
    message.water_level_cm = waterLevelCm;
    message.sensor_valid = valid;
    message.is_sensor_status = messageIndex == 1;
    message.action = ACTION_NONE;
    sendMessage(message);
  }
}

void SensorAcquisitionTask::sendMessage(const CommMessage& message) {
  if (xQueueSend(pendingQueue, &message, 0) != pdPASS) {
    messageSendFailures_ = messageSendFailures_ + 1;
  }
}