#pragma once

#include "core/ITask.h"

class MockTriggerTask final : public ITask {
 public:
  MockTriggerTask(TickType_t periodTicks, ITask& alertTask);
  MockTriggerTask(const MockTriggerTask&) = delete;
  MockTriggerTask& operator=(const MockTriggerTask&) = delete;

  const char* name() const override;
  UBaseType_t priority() const override;
  uint32_t stackSize() const override;
  bool start() override;
  TaskHandle_t handle() const override;
  void release() override;  // Request an extra trigger without shifting the periodic schedule.

 protected:
  void run() override;
  void waitForRelease() override;

 private:
  const TickType_t periodTicks_;
  ITask& alertTask_;
  TaskHandle_t handle_ = nullptr;
  TickType_t periodStart_ = 0;
};
