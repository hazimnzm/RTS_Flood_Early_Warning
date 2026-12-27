#include "tasks/MonitoringLoggingTask.h"

#include <Arduino.h>

#include "core/Clock.h"

namespace {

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
}
