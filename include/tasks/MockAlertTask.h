#pragma once

#include "core/ITask.h"

class MockAlertTask final : public ITask {
 public:
  MockAlertTask(uint8_t ledPin, uint8_t buzzerPin, unsigned int toneHz, TickType_t alertTicks);
  MockAlertTask(const MockAlertTask&) = delete;
  MockAlertTask& operator=(const MockAlertTask&) = delete;

  const char* name() const override;
  UBaseType_t priority() const override;
  uint32_t stackSize() const override;
  bool start() override;
  TaskHandle_t handle() const override;
  void release() override;

 protected:
  void run() override;
  void waitForRelease() override;

 private:
  const uint8_t ledPin_;
  const uint8_t buzzerPin_;
  const unsigned int toneHz_;
  const TickType_t alertTicks_;
  TaskHandle_t handle_ = nullptr;
};
