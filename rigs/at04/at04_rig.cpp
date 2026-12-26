#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "core/Clock.h"
#include "core/SystemTypes.h"
#include "tasks/MonitoringLoggingTask.h"

namespace {

QueueHandle_t logQueue = nullptr;

LogRecord makeRecord(LogType type, TaskId task, uint32_t jobId, uint32_t deadlineUs,
                     int32_t levelMm, int32_t riseMm) {
  const uint64_t releaseUs = nowUs();
  LogRecord record = {};
  record.type = type;
  record.task = task;
  record.jobId = jobId;
  record.releaseUs = releaseUs;
  record.startUs = releaseUs + 100;
  record.finishUs = record.startUs + 800;
  record.deadlineUs = deadlineUs;
  record.levelMm = levelMm;
  record.riseMm = riseMm;
  return record;
}

void producerTask(void*) {
  const LogRecord records[] = {
      makeRecord(LogType::JobTiming, TaskId::AT02, 42, 100000, 2502, 57),
      makeRecord(LogType::FloodConfirmed, TaskId::AT02, 42, 100000, 2502, 57),
      makeRecord(LogType::JobTiming, TaskId::AT03, 1, 100000, 2502, 57),
      makeRecord(LogType::JobTiming, TaskId::AT02, 59, 100000, 1540, -150),
      makeRecord(LogType::FloodCleared, TaskId::AT02, 59, 100000, 1540, -150),
      makeRecord(LogType::JobTiming, TaskId::AT03, 2, 100000, 1540, -150),
      makeRecord(LogType::SensorFault, TaskId::AT01, 60, 20000, 3000, 0),
  };

  for (const LogRecord& record : records) {
    xQueueSend(logQueue, &record, portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  vTaskDelete(nullptr);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("# AT04 monitoring and logging rig");

  logQueue = xQueueCreate(32, sizeof(LogRecord));
  if (logQueue == nullptr) {
    Serial.println("# RIG SETUP FAILED");
    return;
  }

  static MonitoringLoggingTask monitoring(logQueue);
  if (!monitoring.start() ||
      xTaskCreate(producerTask, "AT04Producer", 3072, nullptr, 2, nullptr) != pdPASS) {
    Serial.println("# RIG SETUP FAILED");
  }
}

void loop() {
  vTaskDelay(portMAX_DELAY);
}
