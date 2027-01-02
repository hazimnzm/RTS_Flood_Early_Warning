#include "tasks/FloodAnalysisTask.h"

#include "core/Clock.h"
#include "core/CpuLoad.h"
#include "part3_config.h"

static_assert(FloodDetector::kWindowSize == SharedSensorData::kCapacity,
              "AT02 snapshots exactly one detector window");

FloodAnalysisTask::FloodAnalysisTask(SharedSensorData& sensorData, QueueHandle_t floodQueue,
                                     const ScheduleEpoch& epoch,
                                     const FloodAnalysisConfig& config)
    : sensorData_(sensorData),
      floodQueue_(floodQueue),
      epoch_(epoch),
      iterationsBefore_(config.iterationsBefore),
      iterationsAfter_(config.iterationsAfter),
      detector_(config.detector) {}

const char* FloodAnalysisTask::name() const {
  return "FloodAnalysis";
}

UBaseType_t FloodAnalysisTask::priority() const {
  return 2;
}

uint32_t FloodAnalysisTask::stackSize() const {
  return 4096;
}

bool FloodAnalysisTask::start() {
  if (handle_ != nullptr) {
    return true;
  }
  if (floodQueue_ == nullptr || pendingQueue == nullptr) {
    return false;
  }

  const BaseType_t result = xTaskCreate(
      [](void* context) { static_cast<FloodAnalysisTask*>(context)->run(); },
      name(), stackSize(), this, priority(), &handle_);
  return result == pdPASS;
}

TaskHandle_t FloodAnalysisTask::handle() const {
  return handle_;
}

uint32_t FloodAnalysisTask::floodSendFailures() const {
  return floodSendFailures_;
}

uint32_t FloodAnalysisTask::floodEventsDropped() const {
  return floodEventsDropped_;
}

uint32_t FloodAnalysisTask::messageSendFailures() const {
  return messageSendFailures_;
}

void FloodAnalysisTask::run() {
  const TickType_t periodTicks = pdMS_TO_TICKS(kPeriodUs / 1000);

  delayUntilEpoch(epoch_);
  TickType_t lastWake = epoch_.tick;
  for (uint32_t jobId = 0;; ++jobId) {
    if (jobId > 0) {
      // If job n-1 overran, this returns at once: job n still runs, late, with its
      // own scheduled release. No job is skipped.
      vTaskDelayUntil(&lastWake, periodTicks);
    }
    runJob(jobId);
  }
}

void FloodAnalysisTask::runJob(uint32_t jobId) {
  SensorReading window[SharedSensorData::kCapacity];
  const size_t count = sensorData_.snapshot(window);

  burnIterations(iterationsBefore_);

  // Evaluate each reading once: if AT01 has not pushed a new one, skip the rule
  // but still report this job's timing.
  FloodAssessment assessment;
  assessment.evaluated = false;
  assessment.decision = FloodDecision::None;
  assessment.levelMm = 0;
  assessment.riseMm = 0;
  if (count > 0) {
    const uint32_t newestId = window[count - 1].sampleId;
    if (!haveLastSample_ || newestId != lastSampleId_) {
      haveLastSample_ = true;
      lastSampleId_ = newestId;
      assessment = detector_.evaluate(window, count);
    }
  }

  if (assessment.decision != FloodDecision::None) {
    CommMessage message = {};
    message.msg_id = allocateMessageId();
    message.type = assessment.decision == FloodDecision::Confirmed ? MSG_URGENT : MSG_ROUTINE;
    message.gen_time_ms = getClockMs();
    message.water_level_cm = static_cast<int>(assessment.levelMm / 10);
    message.sensor_valid = true;
    message.action = assessment.decision == FloodDecision::Confirmed ? ACTION_SIREN_ON
                                                                     : ACTION_SIREN_OFF;
    sendMessage(message);
    queueEvent(jobId, assessment);
  }
  // Sends new events, and retries any that failed in earlier jobs. AT03 has the
  // higher priority, so a successful send should preempt this task right here.
  flushPendingEvents();

  // The rest of the job runs after AT03, which is what shows the preemption.
  burnIterations(iterationsAfter_);
}

void FloodAnalysisTask::queueEvent(uint32_t jobId, const FloodAssessment& assessment) {
  if (pendingCount_ >= kMaxPendingEvents) {
    floodEventsDropped_ = floodEventsDropped_ + 1;
    return;
  }
  PendingEvent& slot = pending_[pendingCount_++];
  slot.event.eventId = nextEventId_++;
  slot.event.sourceJobId = jobId;
  slot.event.releasedAtUs = 0;
  slot.event.type = assessment.decision == FloodDecision::Confirmed ? FloodEventType::Confirmed
                                                                    : FloodEventType::Cleared;
  slot.event.levelMm = assessment.levelMm;
  slot.event.riseMm = assessment.riseMm;
  slot.offered = false;
}

void FloodAnalysisTask::flushPendingEvents() {
  size_t sent = 0;
  while (sent < pendingCount_) {
    PendingEvent& pending = pending_[sent];
    if (!pending.offered) {
      // AT03's release time is the first time it was offered; a retry keeps it.
      pending.offered = true;
      pending.event.releasedAtUs = nowUs();
    }
    if (xQueueSend(floodQueue_, &pending.event, 0) != pdPASS) {
      floodSendFailures_ = floodSendFailures_ + 1;
      break;  // keep order: later events wait behind this one
    }
    ++sent;
  }
  for (size_t i = sent; i < pendingCount_; ++i) {
    pending_[i - sent] = pending_[i];
  }
  pendingCount_ -= sent;
}

void FloodAnalysisTask::sendMessage(const CommMessage& message) {
  if (xQueueSend(pendingQueue, &message, 0) != pdPASS) {
    messageSendFailures_ = messageSendFailures_ + 1;
  }
}
