#pragma once

#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "core/ITask.h"
#include "core/ScheduleEpoch.h"
#include "core/SharedSensorData.h"

struct CommMessage;  // defined in part3_config.h

struct SensorAcquisitionConfig {
  uint32_t loadIterations;
};

// AT01 publishes scripted periodic readings for AT02 and routine comm messages.
class SensorAcquisitionTask final : public ITask {
 public:
  static constexpr uint32_t kPeriodUs = 100000;
  static constexpr uint32_t kDeadlineUs = 100000;

  SensorAcquisitionTask(SharedSensorData& sensorData, const ScheduleEpoch& epoch,
                        const SensorAcquisitionConfig& config);
  SensorAcquisitionTask(const SensorAcquisitionTask&) = delete;
  SensorAcquisitionTask& operator=(const SensorAcquisitionTask&) = delete;

  const char* name() const override;
  UBaseType_t priority() const;
  uint32_t stackSize() const;
  bool start() override;
  TaskHandle_t handle() const;

  uint32_t pushFailures() const;
  uint32_t messageSendFailures() const;

 private:
  void run();
  void runJob(uint32_t jobId);
  void sendMessage(const CommMessage& message);

  SharedSensorData& sensorData_;
  const ScheduleEpoch epoch_;
  const SensorAcquisitionConfig config_;
  TaskHandle_t handle_ = nullptr;
  volatile uint32_t pushFailures_ = 0;
  volatile uint32_t messageSendFailures_ = 0;
};