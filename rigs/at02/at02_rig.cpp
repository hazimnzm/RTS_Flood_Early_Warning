// AT02 standalone test rig. Built only by [env:at02_rig]; replaces src/main.cpp.
//
// Runs the real FloodAnalysisTask (AT02) against small stand-ins:
//   fake AT01  prio 3, 100 ms, same epoch, ~1 ms load, pushes a scripted profile
//   fake AT03  prio 4, blocks on the flood queue, ~1 ms load
//   logger     prio 1, the only task that prints (does NOT reproduce AT04's load)
// and prints CSV timing rows plus PASS/FAIL checks at the end.

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "At02Profile.h"
#include "core/Clock.h"
#include "core/CpuLoad.h"
#include "core/ScheduleEpoch.h"
#include "core/SharedSensorData.h"
#include "core/SystemTypes.h"
#include "tasks/FloodAnalysisTask.h"

namespace {

constexpr uint32_t kPeriodUs = 100000;
constexpr uint32_t kAt01DeadlineUs = 100000;
constexpr size_t kMaxProfileSteps = 256;
constexpr uint32_t kTailJobs = 5;  // AT02 jobs after the profile ends (no new sample)
constexpr size_t kMaxJobs = kMaxProfileSteps + kTailJobs;
constexpr size_t kMaxEvents = 8;
constexpr size_t kExpectedEvents = 4;
constexpr UBaseType_t kFloodQueueLength = 4;
constexpr UBaseType_t kLogQueueLength = 32;
constexpr TickType_t kEpochLead = pdMS_TO_TICKS(50);

ProfileStep profile[kMaxProfileSteps];

int64_t diffUs(uint64_t later, uint64_t earlier) {
  return static_cast<int64_t>(later) - static_cast<int64_t>(earlier);
}

void sendLog(QueueHandle_t queue, const LogRecord& record, volatile uint32_t& failures) {
  if (xQueueSend(queue, &record, 0) != pdPASS) {
    failures = failures + 1;
  }
}

// ---------------------------------------------------------------------------
// Stand-in for AT01: same epoch and period as AT02, higher priority.
class FakeSensorTask {
 public:
  FakeSensorTask(SharedSensorData& data, QueueHandle_t logQueue, const ScheduleEpoch& epoch,
                 const ProfileStep* steps, size_t stepCount, uint32_t loadIterations)
      : data_(data), logQueue_(logQueue), epoch_(epoch), steps_(steps),
        stepCount_(stepCount), loadIterations_(loadIterations) {}

  bool start() {
    return xTaskCreate([](void* c) { static_cast<FakeSensorTask*>(c)->run(); },
                       "FakeAT01", 3072, this, 3, &handle_) == pdPASS;
  }
  TaskHandle_t handle() const { return handle_; }
  uint32_t logSendFailures() const { return logSendFailures_; }
  uint32_t pushFailures() const { return pushFailures_; }

 private:
  void run() {
    const TickType_t periodTicks = pdMS_TO_TICKS(kPeriodUs / 1000);
    delayUntilEpoch(epoch_);
    TickType_t lastWake = epoch_.tick;
    for (uint32_t job = 0;; ++job) {
      if (job > 0) {
        vTaskDelayUntil(&lastWake, periodTicks);
      }
      const uint64_t releaseUs = scheduledReleaseUs(epoch_, job, kPeriodUs);
      const uint64_t startUs = nowUs();
      burnIterations(loadIterations_);  // stands in for sampling and filtering
      int32_t level = 0;
      if (job < stepCount_) {  // after the script, stop producing samples
        SensorReading reading;
        reading.sampleId = job;
        reading.sampledAtUs = nowUs();
        reading.levelMm = steps_[job].levelMm;
        reading.valid = steps_[job].valid;
        level = reading.levelMm;
        if (!data_.push(reading)) {
          pushFailures_ = pushFailures_ + 1;
        }
      }
      LogRecord record = {};
      record.type = LogType::JobTiming;
      record.task = TaskId::AT01;
      record.jobId = job;
      record.releaseUs = releaseUs;
      record.startUs = startUs;
      record.finishUs = nowUs();
      record.deadlineUs = kAt01DeadlineUs;
      record.levelMm = level;
      sendLog(logQueue_, record, logSendFailures_);
    }
  }

  SharedSensorData& data_;
  const QueueHandle_t logQueue_;
  const ScheduleEpoch epoch_;
  const ProfileStep* const steps_;
  const size_t stepCount_;
  const uint32_t loadIterations_;
  TaskHandle_t handle_ = nullptr;
  volatile uint32_t logSendFailures_ = 0;
  volatile uint32_t pushFailures_ = 0;
};

// ---------------------------------------------------------------------------
// Stand-in for AT03: sporadic, released by AT02's flood event.
class FakeAlertTask {
 public:
  FakeAlertTask(QueueHandle_t floodQueue, QueueHandle_t logQueue, uint32_t loadIterations)
      : floodQueue_(floodQueue), logQueue_(logQueue), loadIterations_(loadIterations) {}

  bool start() {
    return xTaskCreate([](void* c) { static_cast<FakeAlertTask*>(c)->run(); },
                       "FakeAT03", 3072, this, 4, &handle_) == pdPASS;
  }
  TaskHandle_t handle() const { return handle_; }
  uint32_t logSendFailures() const { return logSendFailures_; }

 private:
  void run() {
    for (;;) {
      FloodEvent event;
      if (xQueueReceive(floodQueue_, &event, portMAX_DELAY) != pdPASS) {
        continue;
      }
      const uint64_t startUs = nowUs();
      burnIterations(loadIterations_);  // stands in for driving the LED/buzzer
      LogRecord record = {};
      record.type = LogType::JobTiming;
      record.task = TaskId::AT03;
      record.jobId = event.eventId;
      record.releaseUs = event.releasedAtUs;
      record.startUs = startUs;
      record.finishUs = nowUs();
      record.deadlineUs = 0;  // AT03's deadline is not under test here
      record.levelMm = event.levelMm;
      record.riseMm = event.riseMm;
      sendLog(logQueue_, record, logSendFailures_);
    }
  }

  const QueueHandle_t floodQueue_;
  const QueueHandle_t logQueue_;
  const uint32_t loadIterations_;
  TaskHandle_t handle_ = nullptr;
  volatile uint32_t logSendFailures_ = 0;
};

// ---------------------------------------------------------------------------
// Logger: the only task that prints. Collects what the checks need.
class RigLogger {
 public:
  RigLogger(QueueHandle_t logQueue, uint32_t at02Jobs, FloodAnalysisTask& at02,
            FakeSensorTask& at01, FakeAlertTask& at03)
      : logQueue_(logQueue), at02Jobs_(at02Jobs), at02_(at02), at01_(at01), at03_(at03) {}

  bool start() {
    return xTaskCreate([](void* c) { static_cast<RigLogger*>(c)->run(); },
                       "RigLogger", 4096, this, 1, &handle_) == pdPASS;
  }

 private:
  struct JobTimes {
    bool seen;
    uint64_t releaseUs;
    uint64_t startUs;
    uint64_t finishUs;
  };
  struct FloodRecord {
    LogType type;
    uint32_t jobId;
    int32_t levelMm;
    int32_t riseMm;
  };

  void run() {
    Serial.println("task,job_id,release_us,start_us,finish_us,start_delay_us,response_us,deadline_met");
    for (;;) {
      LogRecord record;
      if (xQueueReceive(logQueue_, &record, portMAX_DELAY) != pdPASS) {
        continue;
      }
      handle(record);
      if (record.type == LogType::JobTiming && record.task == TaskId::AT02 &&
          record.jobId + 1 >= at02Jobs_) {
        break;
      }
    }
    // Stop the producers, print what is still queued, then judge the run.
    vTaskSuspend(at02_.handle());
    vTaskSuspend(at01_.handle());
    LogRecord record;
    while (xQueueReceive(logQueue_, &record, 0) == pdPASS) {
      handle(record);
    }
    printSummary();
    vTaskDelete(nullptr);
  }

  void handle(const LogRecord& r) {
    if (r.type == LogType::JobTiming) {
      printRow(r);
      if (r.task == TaskId::AT02 && r.jobId < kMaxJobs) {
        JobTimes& t = at02Times_[r.jobId];
        t.seen = true;
        t.releaseUs = r.releaseUs;
        t.startUs = r.startUs;
        t.finishUs = r.finishUs;
      } else if (r.task == TaskId::AT03) {
        if (at03Count_ < kMaxEvents) {
          JobTimes& t = at03Times_[at03Count_];
          t.seen = true;
          t.releaseUs = r.releaseUs;
          t.startUs = r.startUs;
          t.finishUs = r.finishUs;
        }
        ++at03Count_;
      }
      return;
    }
    if (r.type == LogType::FloodConfirmed || r.type == LogType::FloodCleared) {
      const bool confirmed = r.type == LogType::FloodConfirmed;
      Serial.printf("EVENT,%s,at02_job=%lu,level_mm=%ld,rise_mm=%ld\n",
                    confirmed ? "Confirmed" : "Cleared", static_cast<unsigned long>(r.jobId),
                    static_cast<long>(r.levelMm), static_cast<long>(r.riseMm));
      if (floodCount_ < kMaxEvents) {
        FloodRecord& f = floods_[floodCount_];
        f.type = r.type;
        f.jobId = r.jobId;
        f.levelMm = r.levelMm;
        f.riseMm = r.riseMm;
      }
      ++floodCount_;
    }
  }

  static const char* taskName(TaskId id) {
    switch (id) {
      case TaskId::AT01: return "AT01";
      case TaskId::AT02: return "AT02";
      case TaskId::AT03: return "AT03";
      case TaskId::AT04: return "AT04";
    }
    return "?";
  }

  static void printRow(const LogRecord& r) {
    const int64_t startDelay = diffUs(r.startUs, r.releaseUs);
    const int64_t response = diffUs(r.finishUs, r.releaseUs);
    const char* met = r.deadlineUs == 0 ? "n/a"
                      : response <= static_cast<int64_t>(r.deadlineUs) ? "1" : "0";
    Serial.printf("%s,%lu,%llu,%llu,%llu,%lld,%lld,%s\n", taskName(r.task),
                  static_cast<unsigned long>(r.jobId),
                  static_cast<unsigned long long>(r.releaseUs),
                  static_cast<unsigned long long>(r.startUs),
                  static_cast<unsigned long long>(r.finishUs),
                  static_cast<long long>(startDelay), static_cast<long long>(response), met);
  }

  void printSummary() {
    Serial.println("# ---- AT02 rig summary ----");
    Serial.printf("# dropped: at02_flood_send_failures=%lu at02_flood_events_dropped=%lu "
                  "at02_log_send_failures=%lu at01_log_send_failures=%lu "
                  "at01_push_failures=%lu at03_log_send_failures=%lu\n",
                  static_cast<unsigned long>(at02_.floodSendFailures()),
                  static_cast<unsigned long>(at02_.floodEventsDropped()),
                  static_cast<unsigned long>(at02_.logSendFailures()),
                  static_cast<unsigned long>(at01_.logSendFailures()),
                  static_cast<unsigned long>(at01_.pushFailures()),
                  static_cast<unsigned long>(at03_.logSendFailures()));

    const bool eventsOk = checkEvents();
    const bool deadlinesOk = checkDeadlines();
    const bool preemptionOk = checkPreemption();
    Serial.printf("# CHECK events (count and order): %s\n", eventsOk ? "PASS" : "FAIL");
    Serial.printf("# CHECK AT02 deadlines: %s\n", deadlinesOk ? "PASS" : "FAIL");
    Serial.printf("# CHECK preemption on Confirmed: %s\n", preemptionOk ? "PASS" : "FAIL");
    Serial.printf("# RESULT: %s\n", eventsOk && deadlinesOk && preemptionOk ? "PASS" : "FAIL");
  }

  bool checkEvents() const {
    Serial.printf("# events: at02_flood_records=%u at03_jobs=%u expected=%u\n",
                  static_cast<unsigned>(floodCount_), static_cast<unsigned>(at03Count_),
                  static_cast<unsigned>(kExpectedEvents));
    if (floodCount_ != kExpectedEvents || at03Count_ != kExpectedEvents) {
      return false;
    }
    const FloodDetectorConfig limits = FloodDetectorConfig();
    const FloodRecord& rateFlood = floods_[0];
    const FloodRecord& levelFlood = floods_[2];
    const bool order = floods_[0].type == LogType::FloodConfirmed &&
                       floods_[1].type == LogType::FloodCleared &&
                       floods_[2].type == LogType::FloodConfirmed &&
                       floods_[3].type == LogType::FloodCleared;
    // Event 1 must come from the rise rule only, event 3 from the level rule only.
    const bool rateCause = rateFlood.riseMm >= limits.riseThresholdMm &&
                           rateFlood.levelMm < limits.dangerLevelMm;
    const bool levelCause = levelFlood.levelMm >= limits.dangerLevelMm &&
                            levelFlood.riseMm < limits.riseThresholdMm;
    Serial.printf("# events: order=%s first_by_rise=%s second_by_level=%s\n",
                  order ? "ok" : "BAD", rateCause ? "ok" : "BAD", levelCause ? "ok" : "BAD");
    return order && rateCause && levelCause;
  }

  bool checkDeadlines() const {
    bool ok = true;
    uint32_t missing = 0;
    uint32_t missed = 0;
    int64_t worst = 0;
    uint32_t worstJob = 0;
    for (uint32_t job = 0; job < at02Jobs_ && job < kMaxJobs; ++job) {
      const JobTimes& t = at02Times_[job];
      if (!t.seen) {
        ++missing;  // a job we cannot see is a job we cannot vouch for
        ok = false;
        continue;
      }
      const int64_t response = diffUs(t.finishUs, t.releaseUs);
      if (response > worst) {
        worst = response;
        worstJob = job;
      }
      if (response > static_cast<int64_t>(FloodAnalysisTask::kDeadlineUs)) {
        ++missed;
        ok = false;
      }
    }
    Serial.printf("# AT02: jobs=%lu missing=%lu deadline_misses=%lu worst_response_us=%lld (job %lu)\n",
                  static_cast<unsigned long>(at02Jobs_), static_cast<unsigned long>(missing),
                  static_cast<unsigned long>(missed), static_cast<long long>(worst),
                  static_cast<unsigned long>(worstJob));
    return ok;
  }

  bool checkPreemption() const {
    if (floodCount_ != kExpectedEvents || at03Count_ != kExpectedEvents) {
      Serial.println("# preemption: cannot pair events");
      return false;
    }
    bool ok = true;
    // AT03 job k handles AT02's k-th event: both are sent in order.
    for (size_t k = 0; k < kExpectedEvents; ++k) {
      const FloodRecord& f = floods_[k];
      if (f.jobId >= kMaxJobs || !at02Times_[f.jobId].seen) {
        ok = false;
        continue;
      }
      const JobTimes& a2 = at02Times_[f.jobId];
      const JobTimes& a3 = at03Times_[k];
      const bool nested = a2.startUs < a3.startUs && a3.startUs < a3.finishUs &&
                          a3.finishUs < a2.finishUs;
      const bool confirmed = f.type == LogType::FloodConfirmed;
      Serial.printf("# %s at02_job=%lu at02_response_us=%lld at03_response_us=%lld "
                    "at03_start_after_release_us=%lld nested=%s%s\n",
                    confirmed ? "Confirmed" : "Cleared", static_cast<unsigned long>(f.jobId),
                    static_cast<long long>(diffUs(a2.finishUs, a2.releaseUs)),
                    static_cast<long long>(diffUs(a3.finishUs, a3.releaseUs)),
                    static_cast<long long>(diffUs(a3.startUs, a3.releaseUs)),
                    nested ? "yes" : "no", confirmed ? "" : " (not checked)");
      if (confirmed && !nested) {
        ok = false;
      }
    }
    return ok;
  }

  const QueueHandle_t logQueue_;
  const uint32_t at02Jobs_;
  FloodAnalysisTask& at02_;
  FakeSensorTask& at01_;
  FakeAlertTask& at03_;
  TaskHandle_t handle_ = nullptr;

  JobTimes at02Times_[kMaxJobs] = {};
  JobTimes at03Times_[kMaxEvents] = {};
  size_t at03Count_ = 0;
  FloodRecord floods_[kMaxEvents] = {};
  size_t floodCount_ = 0;
};

SharedSensorData sensorData;

void halt(const char* why) {
  Serial.printf("# RIG SETUP FAILED: %s\n", why);
  for (;;) {
    vTaskDelay(portMAX_DELAY);
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("# AT02 flood analysis rig");

  const size_t steps = buildAt02Profile(profile, kMaxProfileSteps);
  if (steps == 0) {
    halt("profile does not fit");
  }
  if (!sensorData.begin()) {
    halt("mutex");
  }
  QueueHandle_t floodQueue = xQueueCreate(kFloodQueueLength, sizeof(FloodEvent));
  QueueHandle_t logQueue = xQueueCreate(kLogQueueLength, sizeof(LogRecord));
  if (floodQueue == nullptr || logQueue == nullptr) {
    halt("queues");
  }

  // Calibrate before any task exists, so nothing preempts the measurement.
  const uint32_t perMs = measureIterationsPerMs();
  Serial.printf("# calibration: iterations_per_ms=%lu\n", static_cast<unsigned long>(perMs));
  Serial.printf("# profile: steps=%u at02_jobs=%u period_us=%lu\n", static_cast<unsigned>(steps),
                static_cast<unsigned>(steps + kTailJobs), static_cast<unsigned long>(kPeriodUs));
  Serial.flush();  // finish printing before the timed part starts

  FloodAnalysisConfig at02Config;
  at02Config.iterationsBefore = perMs;  // ~1 ms before the detector
  at02Config.iterationsAfter = perMs;   // ~1 ms after the event send

  const ScheduleEpoch epoch = captureScheduleEpoch(kEpochLead);

  // Function-local statics: built once, after the queues and epoch exist, and
  // alive for as long as their tasks run.
  static FloodAnalysisTask at02(sensorData, floodQueue, logQueue, epoch, at02Config);
  static FakeSensorTask at01(sensorData, logQueue, epoch, profile, steps, perMs);
  static FakeAlertTask at03(floodQueue, logQueue, perMs);
  static RigLogger logger(logQueue, static_cast<uint32_t>(steps + kTailJobs), at02, at01, at03);

  // Consumers first, then producers. All periodic tasks block until the epoch.
  if (!logger.start() || !at03.start() || !at02.start() || !at01.start()) {
    halt("task creation");
  }
}

void loop() {
  vTaskDelay(portMAX_DELAY);
}
