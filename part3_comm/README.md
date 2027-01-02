# Part 3: Real-Time Communication Verification

Compares FIFO and Urgent-First message selection on a simulated 10 ms link,
using **copies** of AT01-AT04. The Part 2 files outside this folder are untouched.

```
AT01 --routine--+               +--urgent---> AT03 (siren)
                +--> LinkTask --+
AT02 --urgent---+               +--routine--> AT04 (CSV)
```

**Current state:** the copies still behave as in Part 2, and `LinkTask` is a stub. The links in the diagram are TODOs.

Layout mirrors the root project: `.cpp` files in `src/`, headers in `include/`.

## Owners

| Member | File | Job |
|---|---|---|
| 1 (Jaya) | `src/tasks/SensorAcquisitionTask.cpp`, `src/tasks/FloodAnalysisTask.cpp` | AT01 and AT02 send messages |
| 2 (Sanchay) | `src/tasks/LinkTask.cpp` | Select by policy, delay, forward |
| 3 (Shaif) | `src/tasks/WarningControlTask.cpp` | AT03 receives urgent messages, then passes them to AT04 |
| 4 (Kishant) | `src/tasks/MonitoringLoggingTask.cpp` | AT04 receives, stamps routine completion, prints CSV and summary |
| 5 (Hazim) | `src/main.cpp` | Integration, prediction, both runs, demo video |
| 6 (Ezra) | none | Analysis and report |

Shared: `include/part3_config.h`. Tell the team before changing it or a task's `.h` file.

## Shared contract

`CommMessage`: `int msg_id` (shared, unique increasing ID across AT01 and AT02),
`MsgType type`, `float gen_time_ms`, `float link_start_ms`, `float recv_done_ms`,
`int water_level_cm`, `bool sensor_valid`, `bool is_sensor_status`, and
`MsgAction action`. Timestamps use `getClockMs()`. AT01 sends one routine water
level message and one routine sensor-status message per reading.

`TX_DELAY_MS = 10`, `URGENT_DEADLINE_MS = 20`, `ACTIVE_POLICY = POLICY_FIFO`,
`MESSAGE_COUNT = 38` (36 routine reading messages plus confirmed/cleared alerts),
`QUEUE_LENGTH = 8`.

AT01 scripts 20 cm for four readings, 250 cm for four readings, then 20 cm
through reading 18. This triggers one confirmed and one cleared flood decision;
later readings stay at 20 cm.

CSV header:

```
policy,msg_id,type,gen_time_ms,link_start_ms,recv_done_ms,e2e_response_ms,deadline_ms,met_deadline
```

## Build and run

```
cd part3_comm
pio run
```

In VS Code, press F1, **Wokwi: Select Config File**, pick `part3_comm/wokwi.toml`,
then **Wokwi: Start Simulator**.

## Testing alone

- Member 1: read `pendingQueue` temporarily and check IDs, types and timing.
- Member 2: set `TEST_LINK_ONLY` to 1 and fill in the TODO in `src/main.cpp`.
- Member 3: send fake messages to `urgentQueue` and check `routineQueue`.
- Member 4: send fake messages to `routineQueue` and check the CSV.

Do not commit temporary test code.

## Open decision: urgent deadline

If AT02's alert arrives right after the first routine message starts, ideal
urgent response is about 30 ms (FIFO) and 20 ms (Urgent-First). A 20 ms deadline
is then borderline; 25 ms is suggested. Agree before the runs.
