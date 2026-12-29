// Member 2 (Sanchay): simulated fixed-delay link and policy engine.
//
// ACTIVE_POLICY governs which message the LINK sends next. It is separate from
// FreeRTOS task priorities, which only decide which task gets the CPU.
#include "part3_config.h"

void LinkTask(void *pvParameters) {
  (void)pvParameters;

  // TODO: sleep until pendingQueue has a message (no busy polling).
  // TODO: before EVERY selection, collect all waiting messages. Take
  //       linkQueueMutex if your waiting list is shared with another task.
  // TODO: select by ACTIVE_POLICY:
  //         POLICY_FIFO          oldest first
  //         POLICY_URGENT_FIRST  oldest urgent, else oldest routine
  //       Note: xQueueSendToFront would reverse the order of two urgent messages.
  // TODO: set link_start_ms = getClockMs().
  // TODO: wait TX_DELAY_MS. Never interrupt a transmission in progress.
  //       Check the measured delay: vTaskDelay() can be up to 1 tick short.
  // TODO: send MSG_URGENT to urgentQueue (AT03) and MSG_ROUTINE to
  //       routineQueue (AT04).

  for (;;) {
    vTaskDelay(portMAX_DELAY);  // a FreeRTOS task must never return
  }
}
