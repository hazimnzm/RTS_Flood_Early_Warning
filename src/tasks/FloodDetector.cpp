#include "tasks/FloodDetector.h"

FloodDetector::FloodDetector(const FloodDetectorConfig& config) : config_(config) {}

FloodAssessment FloodDetector::evaluate(const SensorReading* readings, size_t count) {
  FloodAssessment result;
  result.evaluated = false;
  result.decision = FloodDecision::None;
  result.levelMm = 0;
  result.riseMm = 0;

  if (readings == nullptr || count < kWindowSize) {
    clearCount_ = 0;
    return result;
  }
  const SensorReading* window = readings + (count - kWindowSize);
  if (!isConsecutiveValidRun(window)) {
    // A fault or gap breaks the run. It also restarts the clear count, so a
    // faulty sensor can never be what clears a warning.
    clearCount_ = 0;
    return result;
  }

  const int32_t level = window[kWindowSize - 1].levelMm;
  const int32_t rise = level - window[0].levelMm;
  result.evaluated = true;
  result.levelMm = level;
  result.riseMm = rise;

  const bool floodCondition = rise >= config_.riseThresholdMm || level >= config_.dangerLevelMm;

  if (!flooding_) {
    if (floodCondition) {
      flooding_ = true;
      clearCount_ = 0;
      result.decision = FloodDecision::Confirmed;
    }
    return result;
  }

  const bool calm = level < config_.clearLevelMm && rise < config_.clearRiseMm;
  if (!calm) {
    clearCount_ = 0;
    return result;
  }
  ++clearCount_;
  if (clearCount_ >= config_.clearJobs) {
    flooding_ = false;
    clearCount_ = 0;
    result.decision = FloodDecision::Cleared;
  }
  return result;
}

bool FloodDetector::flooding() const {
  return flooding_;
}

uint32_t FloodDetector::clearCount() const {
  return clearCount_;
}

const FloodDetectorConfig& FloodDetector::config() const {
  return config_;
}

bool FloodDetector::isConsecutiveValidRun(const SensorReading* window) {
  for (size_t i = 0; i < kWindowSize; ++i) {
    if (!window[i].valid) {
      return false;
    }
    // Sample IDs must follow on with no gap, so the window really spans 300 ms.
    if (i > 0 && window[i].sampleId != window[i - 1].sampleId + 1) {
      return false;
    }
  }
  return true;
}
