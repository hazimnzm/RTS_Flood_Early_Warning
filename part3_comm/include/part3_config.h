// Part 3 shared contract: the single source of truth for all members.
// Tell the whole team before changing anything here.
#pragma once

#include <Arduino.h>
#include <atomic>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

// Which waiting message the link sends next. This is separate from FreeRTOS
// task priorities, which decide which task gets the CPU.
enum CommPolicy { POLICY_FIFO, POLICY_URGENT_FIRST };

enum MsgType { MSG_ROUTINE, MSG_URGENT };

// What AT03 must do. Lets a routine "flood cleared" message still reach AT03.
enum MsgAction { ACTION_NONE, ACTION_SIREN_ON, ACTION_SIREN_OFF };

struct CommMessage {
  int msg_id;          // unique, increasing
  MsgType type;
  float gen_time_ms;   // set by the sender
  float link_start_ms; // set by LinkTask when transmission begins
  float recv_done_ms;  // set by AT03 (urgent) or AT04 (routine)
  int water_level_cm;  // payload, 0-300
  bool sensor_valid;   // set on AT01 reading messages
  bool is_sensor_status;
  MsgAction action;    // ACTION_NONE for routine logs
};

inline int allocateMessageId() {
  static std::atomic<int> nextMessageId{1};
  return nextMessageId.fetch_add(1, std::memory_order_relaxed);
}

// Switch to POLICY_URGENT_FIRST for the second run, then rebuild.
constexpr CommPolicy ACTIVE_POLICY = POLICY_FIFO;

constexpr uint32_t TX_DELAY_MS = 10;
constexpr uint32_t URGENT_DEADLINE_MS = 20;  // same for both policies
constexpr int MESSAGE_COUNT = 38;            // 36 readings plus flood confirmed/cleared
constexpr int QUEUE_LENGTH = 8;

// The one clock used for every timestamp.
inline float getClockMs() {
  return static_cast<float>(esp_timer_get_time() / 1000.0);
}

// Shared handles, defined in src/main.cpp. These queues carry CommMessage.
extern SemaphoreHandle_t linkQueueMutex;  // guards link data shared between tasks
extern QueueHandle_t pendingQueue;        // AT01, AT02 -> LinkTask
extern QueueHandle_t urgentQueue;         // LinkTask -> AT03
extern QueueHandle_t routineQueue;        // LinkTask -> AT04
extern TaskHandle_t linkTaskHandle;

// AT01-AT04 are declared in tasks/.

// Member 2 (Sanchay)
void LinkTask(void *pvParameters);
