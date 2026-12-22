#pragma once

#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "core/ITask.h"

class MockAlertTask;

class MockTriggerTask final : public ITask {
 public:
  MockTriggerTask(TickType_t periodTicks, MockAlertTask& alertTask);
  MockTriggerTask(const MockTriggerTask&) = delete;
  MockTriggerTask& operator=(const MockTriggerTask&) = delete;

  const char* name() const override;
  UBaseType_t priority() const;
  uint32_t stackSize() const;
  bool start() override;
  TaskHandle_t handle() const;
  void release();  // Request an extra trigger without shifting the periodic schedule.

 private:
  void run();
  void waitForRelease();

  const TickType_t periodTicks_;
  MockAlertTask& alertTask_;
  TaskHandle_t handle_ = nullptr;
  TickType_t periodStart_ = 0;
};
