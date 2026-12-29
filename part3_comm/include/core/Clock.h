#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <esp_timer.h>

inline uint64_t nowUs() {
  return static_cast<uint64_t>(esp_timer_get_time());
}

// Formats a nowUs() timestamp as HH:MM:SS.mmm (e.g., 00:01:23.456)
inline std::string formatClock(uint64_t us) {
  const uint64_t totalMs = us / 1000;
  const auto hours = static_cast<unsigned long long>(totalMs / 3600000);
  const auto minutes = static_cast<unsigned int>((totalMs / 60000) % 60);
  const auto seconds = static_cast<unsigned int>((totalMs / 1000) % 60);
  const auto milliseconds = static_cast<unsigned int>(totalMs % 1000);

  char formatted[24];
  std::snprintf(formatted, sizeof(formatted), "%02llu:%02u:%02u.%03u",
                hours, minutes, seconds, milliseconds);
  return formatted;
}
