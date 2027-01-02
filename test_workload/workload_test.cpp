#include <Arduino.h>

#include "core/CpuLoad.h"
#include "tasks/FloodAnalysisTask.h"
#include "tasks/MonitoringLoggingTask.h"
#include "tasks/SensorAcquisitionTask.h"
#include "tasks/WarningControlTask.h"

//powershell -ExecutionPolicy Bypass -File .\run_test.ps1 Normal
//powershell -ExecutionPolicy Bypass -File .\run_test.ps1 Stress
//run this to build the test
namespace {
enum class TestMode : uint8_t { Normal, Stress };
// run_test.ps1 defines WORKLOAD_STRESS to select Stress; the default is Normal.
#ifdef WORKLOAD_STRESS
constexpr TestMode gTestMode = TestMode::Stress;
#else
constexpr TestMode gTestMode = TestMode::Normal;
#endif
constexpr uint32_t kNormalBusyWaitUs = 0;
constexpr uint32_t kStressBusyWaitUs = 85000;
constexpr uint32_t kBusyWaitUs =
    gTestMode == TestMode::Normal ? kNormalBusyWaitUs : kStressBusyWaitUs;
constexpr uint32_t TEST_DURATION_MS = 10000;
constexpr uint64_t kDurationUs = TEST_DURATION_MS * 1000ULL;
static_assert(kBusyWaitUs < SensorAcquisitionTask::kPeriodUs,
              "Leave time each period for lower-priority tasks and idle");

struct ProfileStep {
  uint32_t fromMs;
  uint16_t levelMm;
};

constexpr ProfileStep kProfile[] = {
    {0, 300}, {2000, 900}, {2100, 1500}, {2200, 2600}, {6500, 300},
};

struct RunContext {
  QueueHandle_t logQueue;
  ScheduleEpoch epoch;
  SensorAcquisitionTask* sensor;
  FloodAnalysisTask* analysis;
  WarningControlTask* warning;
};

// Set in setup() before the logger starts. A null logQueue means "not testing yet".
RunContext gRun = {};
uint64_t elapsedUs(uint64_t later, uint64_t earlier) {
  return later >= earlier ? later - earlier : 0;
}

void printHeader() {
  Serial.printf("# test_mode=%s,at01_busy_wait_us_per_job=%u,TEST_DURATION_MS=%u,"
                "freertos_tick_hz=%u\n",
                gTestMode == TestMode::Normal ? "Normal" : "Stress",
                unsigned(kBusyWaitUs), unsigned(TEST_DURATION_MS), unsigned(configTICK_RATE_HZ));
  Serial.printf("# deadlines_us: AT01=%u,AT02=%u,AT03=%u,AT04=%u\n",
                unsigned(SensorAcquisitionTask::kDeadlineUs),
                unsigned(FloodAnalysisTask::kDeadlineUs),
                unsigned(WarningControlTask::kDeadlineUs),
                unsigned(MonitoringLoggingTask::kDeadlineUs));
  Serial.print("# profile (scheduled_ms:level_mm; baseline -> rapid rise -> hold -> clear):");
  for (const auto& step : kProfile) {
    Serial.printf(" %u:%u", unsigned(step.fromMs), unsigned(step.levelMm));
  }
  Serial.println();
  Serial.println(
      "record_type,task,job_id,release_us,start_us,finish_us,received_us,"
      "start_delay_us,response_us,queue_delay_us,at04_deadline_met,"
      "deadline_us,deadline_met,level_mm,rise_mm");
}

// Totals for the records the real AT04 task takes from the log queue.
uint32_t gMisses[5] = {};
uint32_t gJobs = 0;
uint32_t gRows = 0;

void countRecord(const LogRecord& record, uint64_t receivedUs) {
  ++gRows;
  if (record.type == LogType::JobTiming) {
    ++gJobs;
    if (record.deadlineUs != 0 &&
        elapsedUs(record.finishUs, record.releaseUs) > record.deadlineUs) {
      ++gMisses[static_cast<uint8_t>(record.task)];
    }
  }
  if (elapsedUs(receivedUs, record.finishUs) > MonitoringLoggingTask::kDeadlineUs) {
    ++gMisses[static_cast<uint8_t>(TaskId::AT04)];
  }
}

// Runs inside the logger task, between rows, so no row is cut in half.
void finishTest() {
  const uint64_t stoppedUs = nowUs();
  vTaskSuspend(gRun.sensor->handle());
  vTaskSuspend(gRun.analysis->handle());
  vTaskSuspend(gRun.warning->handle());
  Serial.printf("# TEST_COMPLETE,elapsed_ms=%llu.%03u,total_jobs_logged=%u,rows_logged=%u,"
                "AT01_misses=%u,AT02_misses=%u,AT03_misses=%u,AT04_misses=%u,"
                "log_send_failures=%u,records_left_in_queue=%u\n",
                static_cast<unsigned long long>((stoppedUs - gRun.epoch.us) / 1000),
                unsigned((stoppedUs - gRun.epoch.us) % 1000),
                unsigned(gJobs), unsigned(gRows), unsigned(gMisses[1]), unsigned(gMisses[2]),
                unsigned(gMisses[3]), unsigned(gMisses[4]),
                unsigned(gRun.sensor->logSendFailures() + gRun.analysis->logSendFailures() +
                         gRun.warning->logSendFailures()),
                unsigned(uxQueueMessagesWaiting(gRun.logQueue)));
  Serial.flush();
  vTaskSuspend(nullptr);
}
}  // namespace

// The linker also redirects xQueueReceive. Only the real AT04 task reads the log
// queue, so this is where the test counts its records and ends the run.
extern "C" BaseType_t __real_xQueueReceive(QueueHandle_t, void*, TickType_t);

extern "C" BaseType_t __wrap_xQueueReceive(QueueHandle_t queue, void* item, TickType_t ticks) {
  if (gRun.logQueue == nullptr || queue != gRun.logQueue) {
    return __real_xQueueReceive(queue, item, ticks);
  }

  const uint64_t cutoffUs = gRun.epoch.us + kDurationUs;
  for (;;) {
    const uint64_t beforeUs = nowUs();
    if (beforeUs >= cutoffUs) {
      break;
    }
    const TickType_t waitTicks =
        ((cutoffUs - beforeUs) * configTICK_RATE_HZ + 999999) / 1000000;
    if (__real_xQueueReceive(queue, item, waitTicks) != pdPASS) {
      continue;
    }
    const uint64_t receivedUs = nowUs();
    if (receivedUs >= cutoffUs) {
      break;
    }
    countRecord(*static_cast<const LogRecord*>(item), receivedUs);
    return pdPASS;
  }
  finishTest();
  return pdFAIL;  // not reached: finishTest() suspends the logger
}
// The linker redirects the real AT01 ADC call here only in the test build.
// Use the sample index, so even a late job sees the same input in both modes.
extern "C" uint16_t __wrap_analogRead(uint8_t) {
  static uint32_t sampleIndex = 0;
  const uint64_t scheduledUs = uint64_t(sampleIndex++) * SensorAcquisitionTask::kPeriodUs;
  uint16_t levelMm = kProfile[0].levelMm;
  for (const auto& step : kProfile) {
    if (scheduledUs < step.fromMs * 1000ULL) {
      break;
    }
    levelMm = step.levelMm;
  }

  if (scheduledUs < kDurationUs) {
    const int64_t endUs = esp_timer_get_time() + kBusyWaitUs;
    while (esp_timer_get_time() < endUs) {
      // Deliberately occupy AT01's priority level without yielding.
    }
  }

  // Round ADC counts up so AT01's integer conversion returns the exact level.
  return (uint32_t(levelMm) * 4095 + 2999) / 3000;
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);

  static SharedSensorData sensorData;
  if (!sensorData.begin()) {
    Serial.println("# TEST_ERROR: shared sensor initialization failed");
    return;
  }
  const QueueHandle_t floodQueue = xQueueCreate(4, sizeof(FloodEvent));
  const QueueHandle_t logQueue = xQueueCreate(32, sizeof(LogRecord));
  if (floodQueue == nullptr || logQueue == nullptr) {
    Serial.println("# TEST_ERROR: queue creation failed");
    return;
  }

  const uint32_t iterationsPerMs = measureIterationsPerMs();
  printHeader();
  const ScheduleEpoch epoch = captureScheduleEpoch(pdMS_TO_TICKS(50));
  static SensorAcquisitionTask sensor(sensorData, logQueue, epoch, {0, iterationsPerMs});
  static FloodAnalysisTask analysis(sensorData, floodQueue, logQueue, epoch, FloodAnalysisConfig{{}, iterationsPerMs, iterationsPerMs});
  static WarningControlTask warning(floodQueue, logQueue, {9, 18, 2000, iterationsPerMs});
  static MonitoringLoggingTask monitoring(logQueue);
  gRun = {logQueue, epoch, &sensor, &analysis, &warning};
  if (!sensor.start() || !monitoring.start() || !warning.start() || !analysis.start()) {
    Serial.println("# TEST_ERROR: task creation failed");
    for (TaskHandle_t handle : {sensor.handle(), analysis.handle(), warning.handle(),
                                monitoring.handle()}) {
      if (handle != nullptr) {
        vTaskSuspend(handle);
      }
    }
  }
}

void loop() {
  vTaskDelay(portMAX_DELAY);
}
