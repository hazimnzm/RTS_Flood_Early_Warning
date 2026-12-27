#include <Arduino.h>

#include "core/Clock.h"d
#include "core/CpuLoad.h"
#include "core/ITask.h"
#include "core/SharedSensorData.h"
#include "tasks/FloodAnalysisTask.h"
#include "tasks/MonitoringLoggingTask.h"
#include "tasks/SensorAcquisitionTask.h"
#include "tasks/WarningControlTask.h"

namespace {
constexpr uint8_t kPotentiometerPin = 0;
constexpr uint8_t kLedPin = 9;
constexpr uint8_t kBuzzerPin = 18;
constexpr unsigned int kAlertToneHz = 2000;
}  // namespace

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);

  // AT01 writes readings here and AT02 snapshots them. Static storage keeps the
  // buffer alive after setup() returns.
  static SharedSensorData sensorData;
  if (!sensorData.begin()) {
    Serial.println("Failed to initialize shared sensor data");
    return;
  }

  // AT02 sends Confirmed/Cleared events here for AT03 to act on.
  QueueHandle_t floodQueue = xQueueCreate(4, sizeof(FloodEvent));
  // AT02 and AT03 send LogRecord items here for AT04 to print.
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

  // Calibrate before capturing the common epoch so task releases stay aligned.
  const uint32_t iterationsPerMs = measureIterationsPerMs();
  // Give startup 50 ms before the periodic tasks' first scheduled release.
  const ScheduleEpoch epoch = captureScheduleEpoch(pdMS_TO_TICKS(50));
  // Construct the task objects with their shared dependencies. start() below
  // creates the FreeRTOS tasks; these objects must outlive setup().
  static FloodAnalysisTask analysisTask(sensorData, floodQueue, logQueue, epoch,
                                       FloodAnalysisConfig{});
  static SensorAcquisitionTask sensorTask(
      sensorData, logQueue, epoch, SensorAcquisitionConfig{kPotentiometerPin, iterationsPerMs});
  static WarningControlTask warningTask(
      floodQueue, logQueue, WarningControlConfig{kLedPin, kBuzzerPin, kAlertToneHz});
  static MonitoringLoggingTask monitoringTask(logQueue);

  // Start AT04 first so it is waiting for records, then AT03 before AT02.
  ITask* const tasks[] = {&monitoringTask, &warningTask, &analysisTask};
  // Start consumers before their producers.
  ITask* const tasks[] = {&warningTask, &analysisTask, &sensorTask};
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
