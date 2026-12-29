// PART 3 COPY of AT04. Owner: Member 4 (Kishant). Behaviour is still the Part 2 behaviour.
//
// TODO 1: read CommMessage items from routineQueue instead of LogRecord from the
//         old log queue. It carries routine messages from LinkTask and finished
//         urgent messages from AT03.
// TODO 2: for MSG_ROUTINE only, set recv_done_ms = getClockMs() as soon as the
//         reading is handled. Keep AT03's recv_done_ms for MSG_URGENT.
// TODO 3: store every message. Print after MESSAGE_COUNT messages have arrived,
//         so Serial output does not skew the timing.
// TODO 4: print this exact CSV header, then one row per message:
//         policy,msg_id,type,gen_time_ms,link_start_ms,recv_done_ms,e2e_response_ms,deadline_ms,met_deadline
//         e2e_response_ms = recv_done_ms - gen_time_ms. deadline_ms is
//         URGENT_DEADLINE_MS (suggested for routine rows: N/A).
// TODO 5: print a summary, each line starting with '#': delivery order (msg_id
//         list), response time per message, urgent deadline misses.
// TODO 6: stop the Part 2 log output so the CSV stays clean. AT01-AT03 still send
//         LogRecords to the old log queue until their owners remove those calls.

#include "tasks/MonitoringLoggingTask.h"

#include <Arduino.h>

#include <cstdio>
#include <cstring>

#include "core/Clock.h"

namespace {
//Change value to toggle Csv or Pretty log format
//LogFormat::Pretty
//LogFormat::Csv
LogFormat gLogFormat = LogFormat::Csv;

constexpr char kReset[] = "\x1b[0m";
constexpr char kDim[] = "\x1b[2m";
constexpr char kCyan[] = "\x1b[36m";
constexpr char kBlue[] = "\x1b[34m";
constexpr char kBoldRed[] = "\x1b[1;31m";
constexpr char kBoldGreen[] = "\x1b[1;32m";
constexpr char kMagenta[] = "\x1b[35m";
constexpr char kGreen[] = "\x1b[32m";
constexpr char kRed[] = "\x1b[31m";
constexpr char kYellow[] = "\x1b[33m";

void formatTimestampUs(uint64_t us, char* buf, size_t len) {
  std::snprintf(buf, len, "%02llu:%02u.%03u_%03u",
                static_cast<unsigned long long>(us / 60000000),
                static_cast<unsigned>(us / 1000000 % 60),
                static_cast<unsigned>(us / 1000 % 1000),
                static_cast<unsigned>(us % 1000));
}

uint64_t elapsedUs(uint64_t later, uint64_t earlier) {
  return later >= earlier ? later - earlier : 0;
}

const char* taskName(TaskId task) {
  switch (task) {
    case TaskId::AT01: return "AT01";
    case TaskId::AT02: return "AT02";
    case TaskId::AT03: return "AT03";
    case TaskId::AT04: return "AT04";
  }
  return "UNKNOWN";
}

const char* logTypeName(LogType type) {
  switch (type) {
    case LogType::JobTiming: return "JOB_TIMING";
    case LogType::FloodConfirmed: return "FLOOD_CONFIRMED";
    case LogType::FloodCleared: return "FLOOD_CLEARED";
    case LogType::SensorFault: return "SENSOR_FAULT";
  }
  return "UNKNOWN";
}

const char* logTypeColor(LogType type) {
  switch (type) {
    case LogType::JobTiming: return kBlue;
    case LogType::FloodConfirmed:
    case LogType::SensorFault: return kBoldRed;
    case LogType::FloodCleared: return kBoldGreen;
  }
  return kReset;
}

const char* statusColor(const char* status) {
  if (std::strcmp(status, "YES") == 0) return kGreen;
  if (std::strcmp(status, "NO") == 0) return kRed;
  return kReset;
}

// Pretty output starts with the release timestamp, record type, task, and #job ID.
// S/F/RX: job start, job finish, and AT04 receipt timestamps (MM:SS.mmm_uuu).
// SD: start minus release; R: finish minus release; Q: receipt minus finish (ms).
// Q turns yellow above 5 ms as a visual highlight, independent of the AT04 deadline.
// DL: job deadline from release (ms) and whether R met it (N/A if unchecked).
// AT04: whether Q met the logger's 500 ms deadline, so yellow Q can still show [YES].
// For DL and AT04, green [YES] means the deadline was met and red [NO] means it was missed.
// LVL: water level (mm).
// RISE: signed change in water level (mm).
void logRecord(const LogRecord& record, uint64_t receivedUs, uint64_t startDelayUs,
               uint64_t responseUs, uint64_t queueDelayUs,
               const char* at04DeadlineMet, const char* deadlineMet) {
  if (gLogFormat == LogFormat::Csv) {
    Serial.printf("%s,%s,%lu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%s,%lu,%s,%ld,%ld\r\n",
                  logTypeName(record.type), taskName(record.task),
                  static_cast<unsigned long>(record.jobId),
                  static_cast<unsigned long long>(record.releaseUs),
                  static_cast<unsigned long long>(record.startUs),
                  static_cast<unsigned long long>(record.finishUs),
                  static_cast<unsigned long long>(receivedUs),
                  static_cast<unsigned long long>(startDelayUs),
                  static_cast<unsigned long long>(responseUs),
                  static_cast<unsigned long long>(queueDelayUs),
                  at04DeadlineMet, static_cast<unsigned long>(record.deadlineUs),
                  deadlineMet,
                  static_cast<long>(record.levelMm), static_cast<long>(record.riseMm));
    return;
  }

  // Even UINT64_MAX takes only 22 characters after formatting.
  char release[24], start[24], finish[24], received[24];
  formatTimestampUs(record.releaseUs, release, sizeof(release));
  formatTimestampUs(record.startUs, start, sizeof(start));
  formatTimestampUs(record.finishUs, finish, sizeof(finish));
  formatTimestampUs(receivedUs, received, sizeof(received));

  char startDelay[32], response[32], queueDelay[32], deadline[32];
  char level[24], rise[24];
  std::snprintf(startDelay, sizeof(startDelay), "%.2f ms", startDelayUs / 1000.0);
  std::snprintf(response, sizeof(response), "%.2f ms", responseUs / 1000.0);
  std::snprintf(queueDelay, sizeof(queueDelay), "%.2f ms", queueDelayUs / 1000.0);
  std::snprintf(deadline, sizeof(deadline), "%.2f ms", record.deadlineUs / 1000.0);
  std::snprintf(level, sizeof(level), "%ld mm", static_cast<long>(record.levelMm));
  std::snprintf(rise, sizeof(rise), "%+ld mm", static_cast<long>(record.riseMm));

  Serial.printf(
      "%s%-12s%s %s%-15s%s %s%-7s%s %s#%-10lu%s "
      "%sS:%s%-12s  %sF:%s%-12s  %sRX:%s%-12s  "
      "%sSD:%s%-9s  %sR:%s%-9s  %sQ:%s%s%-9s%s  "
      "%sDL:%s%-9s %s[%-3s]%s  %sAT04:%s%s[%-3s]%s  "
      "%sLVL:%s%-7s  %sRISE:%s%s\r\n",
      kCyan, release, kReset,
      logTypeColor(record.type), logTypeName(record.type), kReset,
      kMagenta, taskName(record.task), kReset,
      kDim, static_cast<unsigned long>(record.jobId), kReset,
      kDim, kReset, start, kDim, kReset, finish, kDim, kReset, received,
      kDim, kReset, startDelay,
      kDim, kReset, response,
      kDim, kReset, queueDelayUs > 5000 ? kYellow : kReset,
      queueDelay, kReset,
      kDim, kReset, deadline,
      statusColor(deadlineMet), deadlineMet, kReset,
      kDim, kReset, statusColor(at04DeadlineMet), at04DeadlineMet, kReset,
      kDim, kReset, level, kDim, kReset, rise);
}

}  // namespace

MonitoringLoggingTask::MonitoringLoggingTask(QueueHandle_t logQueue)
    : logQueue_(logQueue) {}

const char* MonitoringLoggingTask::name() const {
  return "MonitoringLogging";
}

UBaseType_t MonitoringLoggingTask::priority() const {
  return 1;
}

uint32_t MonitoringLoggingTask::stackSize() const {
  return 4096;
}

TaskHandle_t MonitoringLoggingTask::handle() const {
  return handle_;
}

uint32_t MonitoringLoggingTask::recordsReceived() const {
  return recordsReceived_;
}

uint32_t MonitoringLoggingTask::historyCount() const {
  return historyCount_;
}

uint32_t MonitoringLoggingTask::queueReceiveFailures() const {
  return queueReceiveFailures_;
}

bool MonitoringLoggingTask::start() {
  if (handle_ != nullptr) {
    return true;
  }
  if (logQueue_ == nullptr) {
    return false;
  }

  const BaseType_t result = xTaskCreate(
      [](void* context) { static_cast<MonitoringLoggingTask*>(context)->run(); },
      name(), stackSize(), this, priority(), &handle_);
  return result == pdPASS;
}

void MonitoringLoggingTask::run() {
  printHeader();
  for (;;) {
    LogRecord record;
    if (xQueueReceive(logQueue_, &record, portMAX_DELAY) == pdPASS) {
      handleRecord(record);
    } else {
      queueReceiveFailures_ = queueReceiveFailures_ + 1;
      Serial.println("AT04 queue receive failed");
    }
  }
}

void MonitoringLoggingTask::handleRecord(const LogRecord& record) {
  const uint64_t receivedUs = nowUs();
  trackHistory(record, receivedUs);
  recordsReceived_ = recordsReceived_ + 1;
  printRecord(record, receivedUs);
}

void MonitoringLoggingTask::trackHistory(const LogRecord& record, uint64_t receivedUs) {
  history_[historyNext_].record = record;
  history_[historyNext_].receivedUs = receivedUs;
  historyNext_ = (historyNext_ + 1) % kHistoryCapacity;
  if (historyCount_ < kHistoryCapacity) {
    historyCount_ = historyCount_ + 1;
  }
}

void MonitoringLoggingTask::printHeader() const {
  if (gLogFormat != LogFormat::Csv) {
    return;
  }
  Serial.println(
      "record_type,task,job_id,release_us,start_us,finish_us,received_us,"
      "start_delay_us,response_us,queue_delay_us,at04_deadline_met,"
      "deadline_us,deadline_met,level_mm,rise_mm");
}

void MonitoringLoggingTask::printRecord(const LogRecord& record,
                                        uint64_t receivedUs) const {
  const uint64_t startDelayUs = elapsedUs(record.startUs, record.releaseUs);
  const uint64_t responseUs = elapsedUs(record.finishUs, record.releaseUs);
  const uint64_t queueDelayUs = elapsedUs(receivedUs, record.finishUs);
  const char* at04DeadlineMet =
      queueDelayUs <= kDeadlineUs ? "YES" : "NO";
  const char* deadlineMet = "N/A";
  if (record.deadlineUs != 0) {
    deadlineMet = responseUs <= record.deadlineUs ? "YES" : "NO";
  }

  logRecord(record, receivedUs, startDelayUs, responseUs, queueDelayUs,
            at04DeadlineMet, deadlineMet);
}
