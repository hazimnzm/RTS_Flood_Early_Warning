#include <Arduino.h>

#include "core/ITask.h"
#include "tasks/MockAlertTask.h"
#include "tasks/MockTriggerTask.h"

namespace {
constexpr uint8_t kPotentiometerPin = 0;
constexpr uint8_t kLedPin = 9;
constexpr uint8_t kBuzzerPin = 18;
constexpr unsigned int kAlertToneHz = 2000;
constexpr TickType_t kTriggerPeriod = pdMS_TO_TICKS(2000);
constexpr TickType_t kAlertDuration = pdMS_TO_TICKS(500);

MockAlertTask alertTask(kLedPin, kBuzzerPin, kAlertToneHz, kAlertDuration);
MockTriggerTask triggerTask(kTriggerPeriod, alertTask);

// Start the consumer before any producer can notify it.
ITask* const tasks[] = {&alertTask, &triggerTask};
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(kPotentiometerPin, INPUT);  // Reserved for the real sensor task.

  for (ITask* task : tasks) {
    if (!task->start()) {
      Serial.printf("Failed to start %s\n", task->name());
      return;
    }
    Serial.printf("Started %s\n", task->name());
  }
}

void loop() {
  vTaskDelay(portMAX_DELAY);
}
