#pragma once
#include <cstdint>

// Synthetic CPU-bound work for reproducing the execution times in our Part 1 model.
//
// The load is a fixed number of iterations, not "spin until nowUs() passes X":
// if a higher-priority task preempts us, the time we spend preempted must NOT
// count as our work, otherwise preemption would hide inside our own C and the
// measured response times would be wrong. It never blocks or delays.

// Runs n iterations of arithmetic whose result the compiler cannot discard.
void burnIterations(uint32_t n);

// Calibration: iterations that take about 1 ms on this CPU. Call from setup()
// before any task starts, so nothing preempts the measurement.
uint32_t measureIterationsPerMs();
