#pragma once

#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "core/ITask.h"
#include "core/ScheduleEpoch.h"
#include "core/SharedSensorData.h"

struct SensorAcquisitionConfig {
  uint8_t sensorPin;
  uint32_t loadIterations;
};

// AT01 samples the sensor periodically and publishes readings for AT02.
class SensorAcquisitionTask final : public ITask {
 public:
  static constexpr uint32_t kPeriodUs = 100000;
  static constexpr uint32_t kDeadlineUs = 100000;

  SensorAcquisitionTask(SharedSensorData& sensorData, QueueHandle_t logQueue,
                        const ScheduleEpoch& epoch, const SensorAcquisitionConfig& config);
  SensorAcquisitionTask(const SensorAcquisitionTask&) = delete;
  SensorAcquisitionTask& operator=(const SensorAcquisitionTask&) = delete;

  const char* name() const override;
  UBaseType_t priority() const;
  uint32_t stackSize() const;
  bool start() override;
  TaskHandle_t handle() const;

  uint32_t pushFailures() const;
  uint32_t logSendFailures() const;

 private:
  void run();
  void runJob(uint32_t jobId);
  void sendLog(const LogRecord& record);

  SharedSensorData& sensorData_;
  const QueueHandle_t logQueue_;
  const ScheduleEpoch epoch_;
  const SensorAcquisitionConfig config_;
  TaskHandle_t handle_ = nullptr;
  volatile uint32_t pushFailures_ = 0;
  volatile uint32_t logSendFailures_ = 0;
};