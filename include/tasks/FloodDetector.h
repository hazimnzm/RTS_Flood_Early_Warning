#pragma once
#include <cstddef>
#include <cstdint>

#include "core/SystemTypes.h"

// All flood thresholds in one place. Values marked PROVISIONAL are not in our
// Part 1 report and must be agreed with the team before the final demo.
struct FloodDetectorConfig {
  // Rapid rise: newest minus oldest of 4 readings (300 ms). From the Part 1 report.
  int32_t riseThresholdMm = 60;
  // Level danger: newest reading at or above this. PROVISIONAL.
  int32_t dangerLevelMm = 2500;
  // Clearing: level below this ... PROVISIONAL.
  int32_t clearLevelMm = 2000;
  // ... and rise below this ...
  int32_t clearRiseMm = 60;
  // ... for this many consecutive evaluated jobs (10 x 100 ms = 1 s). PROVISIONAL.
  uint32_t clearJobs = 10;
};

enum class FloodDecision : uint8_t { None, Confirmed, Cleared };

struct FloodAssessment {
  bool evaluated;          // false if there was no full valid window
  FloodDecision decision;  // an event to send, at most one per flood
  int32_t levelMm;         // newest reading (valid only if evaluated)
  int32_t riseMm;          // newest minus oldest (valid only if evaluated)
};

// The AT02 flood rule. Plain class with no FreeRTOS calls, so it can be tested
// off-target. Not thread-safe: owned by the AT02 task only.
class FloodDetector {
 public:
  static constexpr size_t kWindowSize = 4;  // 4 readings = 3 intervals = 300 ms

  explicit FloodDetector(const FloodDetectorConfig& config);

  // readings: oldest first, as SharedSensorData::snapshot() returns them. Only the
  // newest kWindowSize are used. Call once per new reading.
  FloodAssessment evaluate(const SensorReading* readings, size_t count);

  bool flooding() const;
  uint32_t clearCount() const;
  const FloodDetectorConfig& config() const;

 private:
  static bool isConsecutiveValidRun(const SensorReading* window);

  const FloodDetectorConfig config_;
  bool flooding_ = false;
  uint32_t clearCount_ = 0;
};
