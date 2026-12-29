// Simulated communication link. Owner: Member 2 (Shaif).
//
// Carries one message at a time, TX_DELAY_MS each. ACTIVE_POLICY only chooses
// which WAITING message goes next; a message already on the link is never
// interrupted. AT01 and AT02 send to pendingQueue, and LinkTask forwards to
// urgentQueue (AT03) or routineQueue (AT04).

#include "part3_config.h"

namespace {

struct WaitingMessage {
  CommMessage message;
  uint32_t arrival;  // order taken from pendingQueue, used by FIFO
};

// Fixed-size first-in first-out list, so nothing is allocated while running.
class WaitingList {
 public:
  bool empty() const { return count_ == 0; }
  bool full() const { return count_ == kCapacity; }
  uint32_t firstArrival() const { return items_[head_].arrival; }

  void push(const WaitingMessage& item) {
    items_[(head_ + count_) % kCapacity] = item;
    ++count_;
  }

  CommMessage pop() {
    const CommMessage message = items_[head_].message;
    head_ = (head_ + 1) % kCapacity;
    --count_;
    return message;
  }

 private:
  static constexpr size_t kCapacity = 32;
  WaitingMessage items_[kCapacity] = {};
  size_t head_ = 0;
  size_t count_ = 0;
};

// Only LinkTask touches these, so they do not need linkQueueMutex.
WaitingList urgentList;
WaitingList routineList;
uint32_t nextArrival = 0;

void addToList(const CommMessage& message) {
  WaitingList& list = message.type == MSG_URGENT ? urgentList : routineList;
  list.push({message, nextArrival++});
}

// Moves everything waiting in pendingQueue into the two lists.
void collectPending() {
  CommMessage message;
  if (urgentList.empty() && routineList.empty()) {
    // Nothing to send: sleep until a message arrives.
    while (xQueueReceive(pendingQueue, &message, portMAX_DELAY) != pdPASS) {
    }
    addToList(message);
  }
  // If a list is full, the rest stay safely in pendingQueue until next time.
  while (!urgentList.full() && !routineList.full() &&
         xQueueReceive(pendingQueue, &message, 0) == pdPASS) {
    addToList(message);
  }
}

// collectPending() guarantees at least one list has a message.
CommMessage pickNext() {
  if (urgentList.empty()) {
    return routineList.pop();
  }
  if (routineList.empty()) {
    return urgentList.pop();
  }
  // Both classes are waiting: this is the only place the policy matters.
  if (ACTIVE_POLICY == POLICY_URGENT_FIRST) {
    return urgentList.pop();
  }
  return urgentList.firstArrival() < routineList.firstArrival() ? urgentList.pop()
                                                                : routineList.pop();
}

// Flood ON (urgent) and flood OFF (routine, ACTION_SIREN_OFF) both go to AT03.
// Everything else is a routine log for AT04.
void deliver(const CommMessage& message) {
  const bool forAt03 = message.type == MSG_URGENT || message.action != ACTION_NONE;
  // Waits if the receiver's queue is full, so no message is ever lost.
  xQueueSend(forAt03 ? urgentQueue : routineQueue, &message, portMAX_DELAY);
}

// Runs when the transmission time is over and wakes LinkTask.
void onTransmissionDone(void* linkTask) {
  xTaskNotifyGive(static_cast<TaskHandle_t>(linkTask));
}

}  // namespace

void LinkTask(void* pvParameters) {
  (void)pvParameters;

  // A one-shot microsecond timer, because vTaskDelay() can end up to 1 ms early.
  esp_timer_create_args_t timerArgs = {};
  timerArgs.callback = onTransmissionDone;
  timerArgs.arg = xTaskGetCurrentTaskHandle();
  timerArgs.name = "link_tx";
  esp_timer_handle_t txTimer = nullptr;
  ESP_ERROR_CHECK(esp_timer_create(&timerArgs, &txTimer));

  for (;;) {
    collectPending();
    CommMessage message = pickNext();

    message.link_start_ms = getClockMs();
    // Transmission. Nothing is picked or swapped until this ends. LinkTask sleeps
    // here so the other tasks can run; a busy loop at priority 5 would freeze them.
    ESP_ERROR_CHECK(esp_timer_start_once(txTimer, TX_DELAY_MS * 1000));
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    deliver(message);
  }
}
