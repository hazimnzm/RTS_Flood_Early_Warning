// Member 5 (Hazim): integration entry point.
// Starts the copies of AT01-AT04 (same wiring as Part 2) plus LinkTask.
#include <Arduino.h>

#include "core/CpuLoad.h"
#include "core/SharedSensorData.h"
#include "part3_config.h"
#include "tasks/FloodAnalysisTask.h"
#include "tasks/MonitoringLoggingTask.h"
#include "tasks/SensorAcquisitionTask.h"
#include "tasks/WarningControlTask.h"

// 1 = run LinkTask alone with hand-made messages (Member 2).
#define TEST_LINK_ONLY 0

SemaphoreHandle_t linkQueueMutex = nullptr;
QueueHandle_t pendingQueue = nullptr;
QueueHandle_t urgentQueue = nullptr;
QueueHandle_t routineQueue = nullptr;
TaskHandle_t linkTaskHandle = nullptr;

// Above AT03 (4), so transmissions finish on time. Same for both policy runs.
static constexpr UBaseType_t kLinkPriority = 5;

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);

  linkQueueMutex = xSemaphoreCreateMutex();
  pendingQueue = xQueueCreate(QUEUE_LENGTH, sizeof(CommMessage));
  urgentQueue = xQueueCreate(QUEUE_LENGTH, sizeof(CommMessage));
  routineQueue = xQueueCreate(QUEUE_LENGTH, sizeof(CommMessage));
  if (linkQueueMutex == nullptr || pendingQueue == nullptr || urgentQueue == nullptr ||
      routineQueue == nullptr) {
    Serial.println("# Failed to create mutex or queues");
    return;
  }

  Serial.printf("# Part 3 ready, policy=%s\n",
                ACTIVE_POLICY == POLICY_FIFO ? "FIFO" : "URGENT_FIRST");

  if (xTaskCreate(LinkTask, "Link", 4096, nullptr, kLinkPriority, &linkTaskHandle) != pdPASS) {
    Serial.println("# Failed to start LinkTask");
    return;
  }

#if TEST_LINK_ONLY
  // TODO (Member 2): send hand-made messages to pendingQueue, then read
  // urgentQueue and routineQueue and print the order and link_start_ms.
#else
  static SharedSensorData sensorData;
  if (!sensorData.begin()) {
    Serial.println("# Failed to initialize shared sensor data");
    return;
  }
  QueueHandle_t floodQueue = xQueueCreate(4, sizeof(FloodEvent));
  QueueHandle_t logQueue = xQueueCreate(32, sizeof(LogRecord));
  if (floodQueue == nullptr || logQueue == nullptr) {
    Serial.println("# Failed to create flood or log queue");
    return;
  }

  const uint32_t iterationsPerMs = measureIterationsPerMs();
  const ScheduleEpoch epoch = captureScheduleEpoch(pdMS_TO_TICKS(50));

  static FloodAnalysisTask at02(sensorData, floodQueue, logQueue, epoch, FloodAnalysisConfig{});
  static SensorAcquisitionTask at01(sensorData, logQueue, epoch,
                                    SensorAcquisitionConfig{0, iterationsPerMs});
  static WarningControlTask at03(floodQueue, logQueue, WarningControlConfig{9, 18, 2000});
  static MonitoringLoggingTask at04(logQueue);

  ITask* const tasks[] = {&at01, &at04, &at03, &at02};
  for (ITask* task : tasks) {
    if (!task->start()) {
      Serial.printf("# Failed to start %s\n", task->name());
      return;
    }
  }
#endif

  // TODO (Member 5): after merging, run once with POLICY_FIFO and once with
  // POLICY_URGENT_FIRST (change ACTIVE_POLICY in part3_config.h).
}

void loop() {
  vTaskDelay(portMAX_DELAY);
}
