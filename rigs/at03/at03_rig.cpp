// AT03 test rig. Built only by [env:at03_rig]; replaces src/main.cpp.
//
// Runs the real AT03 (WarningControlTask) with the real AT02 (FloodAnalysisTask).
// Stand-ins:
//   fake AT01  prio 3, 100 ms, ~1 ms load, pushes Sanchay's scripted profile
//   logger     prio 1, the only task that prints (does NOT reproduce AT04's load)
// Prints every AT03 job and the AT02 job that raised it, then PASS/FAIL checks.

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "../at02/At02Profile.h"
#include "core/Clock.h"
#include "core/CpuLoad.h"
#include "core/ScheduleEpoch.h"
#include "core/SharedSensorData.h"
#include "core/SystemTypes.h"
#include "tasks/FloodAnalysisTask.h"
#include "tasks/WarningControlTask.h"

namespace {

constexpr uint8_t kLedPin = 9;
constexpr uint8_t kBuzzerPin = 18;
constexpr unsigned int kSirenHz = 2000;
constexpr uint32_t kPeriodUs = 100000;
constexpr size_t kMaxSteps = 256;
constexpr uint32_t kExpectedEvents = 4;  // Confirmed, Cleared, Confirmed, Cleared

ProfileStep profile[kMaxSteps];
size_t stepCount = 0;
uint32_t iterationsPerMs = 0;
ScheduleEpoch epoch;
SharedSensorData sensorData;
QueueHandle_t floodQueue = nullptr;
QueueHandle_t logQueue = nullptr;
FloodAnalysisTask* at02 = nullptr;
WarningControlTask* at03 = nullptr;
volatile uint32_t pushFailures = 0;

void fakeSensorTask(void*) {
  delayUntilEpoch(epoch);
  TickType_t lastWake = epoch.tick;
  for (uint32_t job = 0; job < stepCount; ++job) {
    if (job > 0) {
      vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(kPeriodUs / 1000));
    }
    burnIterations(iterationsPerMs);
    SensorReading reading;
    reading.sampleId = job;
    reading.sampledAtUs = nowUs();
    reading.levelMm = profile[job].levelMm;
    reading.valid = profile[job].valid;
    if (!sensorData.push(reading)) {
      pushFailures = pushFailures + 1;
    }
  }
  vTaskDelete(nullptr);
}

void printRow(const LogRecord& r, const char* siren) {
  const uint32_t startDelay = static_cast<uint32_t>(r.startUs - r.releaseUs);
  const uint32_t response = static_cast<uint32_t>(r.finishUs - r.releaseUs);
  Serial.printf("AT0%u,%lu,%llu,%llu,%llu,%lu,%lu,%s,%s\r\n", static_cast<unsigned>(r.task),
                static_cast<unsigned long>(r.jobId), static_cast<unsigned long long>(r.releaseUs),
                static_cast<unsigned long long>(r.startUs),
                static_cast<unsigned long long>(r.finishUs),
                static_cast<unsigned long>(startDelay), static_cast<unsigned long>(response),
                response <= r.deadlineUs ? "YES" : "MISS", siren);
}

void loggerTask(void*) {
  Serial.println("task,job,release_us,start_us,finish_us,start_delay_us,response_us,deadline_met,siren");
  LogRecord warning = {};
  LogRecord record;
  uint32_t events = 0;
  uint32_t at03Jobs = 0;
  uint32_t misses = 0;
  uint32_t worstUs = 0;
  bool preempted = true;
  bool sirenCorrect = true;

  for (;;) {
    xQueueReceive(logQueue, &record, portMAX_DELAY);
    if (record.task == TaskId::AT03) {
      warning = record;
      ++at03Jobs;
      const uint32_t response = static_cast<uint32_t>(record.finishUs - record.releaseUs);
      worstUs = response > worstUs ? response : worstUs;
      misses += response > record.deadlineUs ? 1 : 0;
      printRow(record, at03->sirenOn() ? "ON" : "OFF");
    } else if (record.type == LogType::FloodConfirmed || record.type == LogType::FloodCleared) {
      // AT02 sends this right after the job that raised the event.
      ++events;
      printRow(record, "-");
      const bool nested = record.startUs < warning.startUs && warning.finishUs < record.finishUs;
      const bool wantOn = record.type == LogType::FloodConfirmed;
      const bool sirenOk = at03->sirenOn() == wantOn;  // LED and buzzer: check by eye
      preempted = preempted && nested;
      sirenCorrect = sirenCorrect && sirenOk;
      Serial.printf("# %s level_mm=%ld rise_mm=%ld at03_inside_at02=%s siren_correct=%s\r\n",
                    wantOn ? "Confirmed" : "Cleared", static_cast<long>(record.levelMm),
                    static_cast<long>(record.riseMm), nested ? "yes" : "NO", sirenOk ? "yes" : "NO");
    }
    if (record.task == TaskId::AT02 && record.type == LogType::JobTiming &&
        record.jobId >= stepCount + 2) {
      break;
    }
  }

  const uint32_t lost = at02->floodSendFailures() + at02->floodEventsDropped() +
                        at02->logSendFailures() + at03->logSendFailures() + pushFailures;
  const bool countOk = events == kExpectedEvents && at03Jobs == kExpectedEvents;
  Serial.printf("# AT03 jobs=%lu deadline_misses=%lu worst_response_us=%lu lost_messages=%lu\r\n",
                static_cast<unsigned long>(at03Jobs), static_cast<unsigned long>(misses),
                static_cast<unsigned long>(worstUs), static_cast<unsigned long>(lost));
  Serial.printf("# CHECK events: %s\r\n", countOk ? "PASS" : "FAIL");
  Serial.printf("# CHECK AT03 deadlines: %s\r\n", misses == 0 ? "PASS" : "FAIL");
  Serial.printf("# CHECK AT03 preempts AT02: %s\r\n", preempted ? "PASS" : "FAIL");
  Serial.printf("# CHECK siren state: %s\r\n", sirenCorrect ? "PASS" : "FAIL");
  Serial.printf("# RESULT: %s\r\n",
                countOk && misses == 0 && preempted && sirenCorrect && lost == 0 ? "PASS" : "FAIL");
  vTaskSuspend(at02->handle());
  vTaskDelete(nullptr);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("# AT03 warning control rig (real AT02)");

  stepCount = buildAt02Profile(profile, kMaxSteps);
  floodQueue = xQueueCreate(4, sizeof(FloodEvent));
  logQueue = xQueueCreate(32, sizeof(LogRecord));
  iterationsPerMs = measureIterationsPerMs();  // before any task starts
  if (stepCount == 0 || !sensorData.begin() || floodQueue == nullptr || logQueue == nullptr) {
    Serial.println("# RIG SETUP FAILED");
    return;
  }
  Serial.flush();
  epoch = captureScheduleEpoch(pdMS_TO_TICKS(50));

  FloodAnalysisConfig at02Config;
  at02Config.iterationsBefore = iterationsPerMs;
  at02Config.iterationsAfter = iterationsPerMs;
  static FloodAnalysisTask analysis(sensorData, floodQueue, logQueue, epoch, at02Config);
  static WarningControlTask warning(
      floodQueue, logQueue,
      WarningControlConfig{kLedPin, kBuzzerPin, kSirenHz, iterationsPerMs});
  at02 = &analysis;
  at03 = &warning;

  // Consumers first, then producers.
  if (xTaskCreate(loggerTask, "RigLogger", 4096, nullptr, 1, nullptr) != pdPASS ||
      !warning.start() || !analysis.start() ||
      xTaskCreate(fakeSensorTask, "FakeAT01", 3072, nullptr, 3, nullptr) != pdPASS) {
    Serial.println("# RIG SETUP FAILED");
  }
}

void loop() {
  vTaskDelay(portMAX_DELAY);
}
