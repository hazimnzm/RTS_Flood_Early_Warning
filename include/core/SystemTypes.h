#pragma once
#include <cstddef>
#include <cstdint>

// Shared message formats between AT01-AT04. Plain data only, no FreeRTOS types,
// so these can be copied through queues and unit-tested off-target.

enum class TaskId : uint8_t { AT01 = 1, AT02 = 2, AT03 = 3, AT04 = 4 };

// AT01 -> AT02. Level in integer millimetres (0-3000 = 0-300 cm).
struct SensorReading {
  uint32_t sampleId;
  uint64_t sampledAtUs;   // nowUs()
  int32_t levelMm;
  bool valid;
};

// AT02 -> AT03, sent through a FreeRTOS queue.
enum class FloodEventType : uint8_t { Confirmed, Cleared };
struct FloodEvent {
  uint32_t eventId;       // AT03 uses this as its job ID
  uint32_t sourceJobId;   // AT02 job that raised it
  uint64_t releasedAtUs;  // AT03's release time
  FloodEventType type;
  int32_t levelMm;
  int32_t riseMm;         // newest minus oldest of the 4 readings
};

// Everyone -> AT04, sent through a FreeRTOS queue.
enum class LogType : uint8_t { JobTiming, FloodConfirmed, FloodCleared, SensorFault };
enum class LogFormat : uint8_t {
  Csv,    // Raw CSV for recording / Excel / Python analysis
  Pretty  // Colored, aligned output with MM:SS.mmm_uuu timestamps
};
struct LogRecord {
  LogType type;
  TaskId task;
  uint32_t jobId;
  uint64_t releaseUs;
  uint64_t startUs;
  uint64_t finishUs;
  uint32_t deadlineUs;    // relative to releaseUs; 0 = no deadline checked
  int32_t levelMm;
  int32_t riseMm;
};
