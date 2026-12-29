#pragma once
#include <cstddef>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "core/SystemTypes.h"

// Ring buffer of the latest sensor readings, written by AT01 and read by AT02.
// Guarded by a FreeRTOS mutex, which gives priority inheritance. The lock is held
// only while copying readings in or out: no computing, logging or printing inside.
class SharedSensorData {
 public:
  static constexpr size_t kCapacity = 4;  // 4 readings = 3 intervals = 300 ms

  SharedSensorData() = default;
  SharedSensorData(const SharedSensorData&) = delete;
  SharedSensorData& operator=(const SharedSensorData&) = delete;

  bool begin();                                       // creates the mutex; call in setup()
  bool push(const SensorReading& reading);            // AT01
  size_t snapshot(SensorReading (&out)[kCapacity]);   // AT02, oldest first

 private:
  SemaphoreHandle_t mutex_ = nullptr;
  SensorReading readings_[kCapacity] = {};
  size_t count_ = 0;
  size_t next_ = 0;
};
