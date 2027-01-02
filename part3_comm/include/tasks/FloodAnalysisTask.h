#pragma once

#include <cstddef>
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "core/ITask.h"
#include "core/ScheduleEpoch.h"
#include "core/SharedSensorData.h"
#include "core/SystemTypes.h"
#include "tasks/FloodDetector.h"

struct CommMessage;  // defined in part3_config.h

struct FloodAnalysisConfig {
  FloodDetectorConfig detector;
  // Synthetic CPU load around the detector, from measureIterationsPerMs().
  uint32_t iterationsBefore = 0;  // burned before the detector runs (about 1 ms)
  uint32_t iterationsAfter = 0;   // burned after any flood event is sent (about 1 ms)
};

// AT02, Flood Analysis. Periodic, 100 ms period, 100 ms relative deadline.
// Reads the latest 4 readings from AT01, runs the flood rule, and sends
// communication messages plus flood events for the current AT03 implementation.
// Never blocks on a queue and never prints.
class FloodAnalysisTask final : public ITask {
 public:
  static constexpr uint32_t kPeriodUs = 100000;
  static constexpr uint32_t kDeadlineUs = 100000;

  // floodQueue items: FloodEvent. Communication messages go to pendingQueue.
  FloodAnalysisTask(SharedSensorData& sensorData, QueueHandle_t floodQueue,
                    const ScheduleEpoch& epoch,
                    const FloodAnalysisConfig& config);
  FloodAnalysisTask(const FloodAnalysisTask&) = delete;
  FloodAnalysisTask& operator=(const FloodAnalysisTask&) = delete;

  const char* name() const override;
  UBaseType_t priority() const;
  uint32_t stackSize() const;
  bool start() override;
  TaskHandle_t handle() const;

  // Diagnostics, safe to read from another task (single writer, 32-bit values).
  uint32_t floodSendFailures() const;  // failed xQueueSend attempts on the flood queue
  uint32_t floodEventsDropped() const;  // events lost because the retry buffer was full
  uint32_t messageSendFailures() const;  // communication messages lost

 private:
  struct PendingEvent {
    FloodEvent event;
    bool offered;  // releasedAtUs has been set by a first send attempt
  };
  static constexpr size_t kMaxPendingEvents = 4;

  void run();
  void runJob(uint32_t jobId);
  void queueEvent(uint32_t jobId, const FloodAssessment& assessment);
  void flushPendingEvents();
  void sendMessage(const CommMessage& message);

  SharedSensorData& sensorData_;
  const QueueHandle_t floodQueue_;
  const ScheduleEpoch epoch_;
  const uint32_t iterationsBefore_;
  const uint32_t iterationsAfter_;
  FloodDetector detector_;
  TaskHandle_t handle_ = nullptr;

  bool haveLastSample_ = false;
  uint32_t lastSampleId_ = 0;
  uint32_t nextEventId_ = 1;
  PendingEvent pending_[kMaxPendingEvents] = {};
  size_t pendingCount_ = 0;

  volatile uint32_t floodSendFailures_ = 0;
  volatile uint32_t floodEventsDropped_ = 0;
  volatile uint32_t messageSendFailures_ = 0;
};
