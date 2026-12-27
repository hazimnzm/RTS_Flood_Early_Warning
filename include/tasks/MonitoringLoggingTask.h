#pragma once

#include <cstddef>
#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "core/ITask.h"
#include "core/SystemTypes.h"

// AT04, Monitoring and Logging. Event-driven, low priority (1), 500 ms
// relative deadline. Reads LogRecord items from the shared log queue, keeps a
// bounded history and prints one CSV row per record.
class MonitoringLoggingTask final : public ITask {
 public:
  static constexpr uint32_t kDeadlineUs = 500000;
  static constexpr size_t kHistoryCapacity = 64;

  explicit MonitoringLoggingTask(QueueHandle_t logQueue);
  MonitoringLoggingTask(const MonitoringLoggingTask&) = delete;
  MonitoringLoggingTask& operator=(const MonitoringLoggingTask&) = delete;

  const char* name() const override;
  UBaseType_t priority() const;
  uint32_t stackSize() const;
  bool start() override;
  TaskHandle_t handle() const;

  uint32_t recordsReceived() const;
  uint32_t historyCount() const;
  uint32_t queueReceiveFailures() const;

 private:
  struct HistoryEntry {
    LogRecord record;
    uint64_t receivedUs;
  };

  void run();
  void handleRecord(const LogRecord& record);
  void trackHistory(const LogRecord& record, uint64_t receivedUs);
  void printHeader() const;
  void printRecord(const LogRecord& record, uint64_t receivedUs) const;

  const QueueHandle_t logQueue_;
  TaskHandle_t handle_ = nullptr;
  HistoryEntry history_[kHistoryCapacity] = {};
  size_t historyNext_ = 0;
  volatile uint32_t historyCount_ = 0;
  volatile uint32_t recordsReceived_ = 0;
  volatile uint32_t queueReceiveFailures_ = 0;
};
