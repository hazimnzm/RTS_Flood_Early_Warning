#include "../../include/mocktasks/MockTriggerTask.h"

#include "../../include/mocktasks/MockAlertTask.h"

MockTriggerTask::MockTriggerTask(TickType_t periodTicks, MockAlertTask& alertTask)
    : periodTicks_(periodTicks), alertTask_(alertTask) {}

const char* MockTriggerTask::name() const {
  return "MockTrigger";
}

UBaseType_t MockTriggerTask::priority() const {
  return 2;
}

uint32_t MockTriggerTask::stackSize() const {
  return 2048;
}

bool MockTriggerTask::start() {
  if (handle_ != nullptr) {
    return true;
  }
  if (periodTicks_ == 0 || periodTicks_ == portMAX_DELAY) {
    return false;
  }

  const BaseType_t result = xTaskCreate(
      [](void* context) { static_cast<MockTriggerTask*>(context)->run(); },
      name(), stackSize(), this, priority(), &handle_);
  return result == pdPASS;
}

TaskHandle_t MockTriggerTask::handle() const {
  return handle_;
}

void MockTriggerTask::release() {
  if (handle_ != nullptr) {
    xTaskNotifyGive(handle_);
  }
}

void MockTriggerTask::run() {
  periodStart_ = xTaskGetTickCount();
  for (;;) {
    waitForRelease();
    alertTask_.release();
  }
}

void MockTriggerTask::waitForRelease() {
  const TickType_t elapsed = xTaskGetTickCount() - periodStart_;
  const TickType_t remaining = elapsed < periodTicks_ ? periodTicks_ - elapsed : 0;
  ulTaskNotifyTake(pdTRUE, remaining);

  // Advance by whole periods so an early notification does not reset the cadence.
  const TickType_t elapsedAfterWait = xTaskGetTickCount() - periodStart_;
  periodStart_ += (elapsedAfterWait / periodTicks_) * periodTicks_;
}
