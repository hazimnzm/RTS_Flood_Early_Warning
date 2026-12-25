#include <Arduino.h>

#include "core/Clock.h"
#include "core/ITask.h"
#include "core/SharedSensorData.h"
#include "tasks/FloodAnalysisTask.h"
#include "tasks/WarningControlTask.h"

namespace {
constexpr uint8_t kPotentiometerPin = 0;
constexpr uint8_t kLedPin = 9;
constexpr uint8_t kBuzzerPin = 18;
constexpr unsigned int kAlertToneHz = 2000;
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(kPotentiometerPin, INPUT);  // Reserved for the real sensor task.

  // This is a buffer, not a task. AT02 reads it; the future sensor task will
  // write to it. Static storage keeps the buffer alive after setup() returns.
  static SharedSensorData sensorData;
  if (!sensorData.begin()) {
    Serial.println("Failed to initialize shared sensor data");
    return;
  }

  // AT02 sends Confirmed/Cleared events here for AT03 to act on.
  QueueHandle_t floodQueue = xQueueCreate(4, sizeof(FloodEvent));
  // Both tasks require a log queue to start. Nobody drains it yet, so records
  // aren't printed and new records are dropped once the queue fills.
  // TODO: Connect the real logger to this queue.
  QueueHandle_t logQueue = xQueueCreate(32, sizeof(LogRecord));

  if (floodQueue == nullptr || logQueue == nullptr) {
    // Free whichever queue was created before aborting setup.
    if (floodQueue != nullptr) {
      vQueueDelete(floodQueue);
    }
    if (logQueue != nullptr) {
      vQueueDelete(logQueue);
    }
    Serial.println("Failed to create flood or log queue");
    return;
  }

  // Give startup 50 ms before AT02's first scheduled release.
  const ScheduleEpoch epoch = captureScheduleEpoch(pdMS_TO_TICKS(50));
  // Construct the task objects with their shared dependencies. start() below
  // creates the FreeRTOS tasks; these objects must outlive setup().
  static FloodAnalysisTask analysisTask(sensorData, floodQueue, logQueue, epoch,
                                       FloodAnalysisConfig{});
  static WarningControlTask warningTask(
      floodQueue, logQueue, WarningControlConfig{kLedPin, kBuzzerPin, kAlertToneHz});

  // Start AT03 before AT02 can send it flood events.
  ITask* const tasks[] = {&warningTask, &analysisTask};
  for (ITask* task : tasks) {
    const bool started = task->start();
    const auto timestamp = formatClock(nowUs());
    Serial.printf("%s %s (uptime: %s)\n",
                  started ? "Started" : "Failed to start", task->name(), timestamp.c_str());
    if (!started) {
      return;
    }
  }
}

void loop() {
  // FreeRTOS tasks do the work, so the Arduino loop can stay idle.
  vTaskDelay(portMAX_DELAY);
}
