#include "core/SharedSensorData.h"

namespace {
// The lock is only held for a few struct copies, so a waiter should get it within
// microseconds. The bound only guards against misuse (e.g. calling before begin()).
const TickType_t kLockTimeout = pdMS_TO_TICKS(10);
}  // namespace

bool SharedSensorData::begin() {
  if (mutex_ == nullptr) {
    mutex_ = xSemaphoreCreateMutex();
  }
  return mutex_ != nullptr;
}

bool SharedSensorData::push(const SensorReading& reading) {
  if (mutex_ == nullptr || xSemaphoreTake(mutex_, kLockTimeout) != pdTRUE) {
    return false;
  }
  readings_[next_] = reading;
  next_ = (next_ + 1) % kCapacity;
  if (count_ < kCapacity) {
    ++count_;
  }
  xSemaphoreGive(mutex_);
  return true;
}

size_t SharedSensorData::snapshot(SensorReading (&out)[kCapacity]) {
  if (mutex_ == nullptr || xSemaphoreTake(mutex_, kLockTimeout) != pdTRUE) {
    return 0;
  }
  const size_t count = count_;
  const size_t oldest = (next_ + kCapacity - count) % kCapacity;
  for (size_t i = 0; i < count; ++i) {
    out[i] = readings_[(oldest + i) % kCapacity];
  }
  xSemaphoreGive(mutex_);
  return count;
}
