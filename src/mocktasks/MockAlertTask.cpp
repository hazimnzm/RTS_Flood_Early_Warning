#include "../../include/mocktasks/MockAlertTask.h"

#include <Arduino.h>

MockAlertTask::MockAlertTask(uint8_t ledPin, uint8_t buzzerPin, unsigned int toneHz,
                             TickType_t alertTicks)
    : ledPin_(ledPin), buzzerPin_(buzzerPin), toneHz_(toneHz), alertTicks_(alertTicks) {}

const char* MockAlertTask::name() const {
  return "MockAlert";
}

UBaseType_t MockAlertTask::priority() const {
  return 3;
}

uint32_t MockAlertTask::stackSize() const {
  return 3072;
}

bool MockAlertTask::start() {
  if (handle_ != nullptr) {
    return true;
  }
  if (toneHz_ == 0 || alertTicks_ == 0 || alertTicks_ == portMAX_DELAY) {
    return false;
  }

  pinMode(ledPin_, OUTPUT);
  digitalWrite(ledPin_, LOW);
  pinMode(buzzerPin_, OUTPUT);
  digitalWrite(buzzerPin_, LOW);

  const BaseType_t result = xTaskCreate(
      [](void* context) { static_cast<MockAlertTask*>(context)->run(); },
      name(), stackSize(), this, priority(), &handle_);
  return result == pdPASS;
}

TaskHandle_t MockAlertTask::handle() const {
  return handle_;
}

void MockAlertTask::release() {
  if (handle_ != nullptr) {
    xTaskNotifyGive(handle_);
  }
}

void MockAlertTask::run() {
  for (;;) {
    waitForRelease();
    digitalWrite(ledPin_, HIGH);
    tone(buzzerPin_, toneHz_);
    vTaskDelay(alertTicks_);
    noTone(buzzerPin_);
    digitalWrite(ledPin_, LOW);
  }
}

void MockAlertTask::waitForRelease() {
  // Consume one notification, preserving any releases received during an alert.
  ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
}
