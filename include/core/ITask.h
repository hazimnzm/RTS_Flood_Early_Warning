#pragma once

#include <cstdint>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

class ITask {
 public:
  virtual ~ITask() = default;

  virtual const char* name() const = 0;
  virtual UBaseType_t priority() const = 0;  // Higher number means higher priority.
  virtual uint32_t stackSize() const = 0;    // Stack depth in bytes on ESP32.

  // Start from setup and keep this object alive while its task is running.
  virtual bool start() = 0;
  virtual TaskHandle_t handle() const = 0;  // Read-only; nullptr before a successful start.

  // Trigger from task context without exposing the synchronization primitive.
  virtual void release() = 0;

 protected:
  virtual void run() = 0;
  virtual void waitForRelease() = 0;
};
