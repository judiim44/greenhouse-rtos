#ifndef RTOS_METRICS_H
#define RTOS_METRICS_H

#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// ── Per-task timing container ─────────────────────────────────────────────
typedef struct {
    const char* name;
    uint32_t    wcet_us;           // worst-case execution time seen (us)
    uint32_t    maxJitter_us;      // worst |actual_period - nominal_period| (us)
    uint32_t    missedDeadlines;   // times execTime exceeded deadline_us
    uint32_t    deadline_us;       // 0 = no deadline check
    uint32_t    period_us;         // nominal period; 0 = event-driven
    uint32_t    lastCycleStart_us; // micros() at last wake (jitter reference)
} TaskMetrics_t;

// ── Queue send-to-receive latency (SensorTask → ProcessTask) ─────────────
// Written just before xQueueSend; read just after xQueueReceive
extern volatile uint32_t g_queueSendTime_us;
extern volatile uint32_t g_queueLatency_us;     // most recent measurement
extern volatile uint32_t g_maxQueueLatency_us;  // running maximum

// ── Semaphore give-to-take wake delay (ProcessTask → FeedbackTask) ────────
// Written just before xSemaphoreGive(alertSemaphore)
extern volatile uint32_t g_semGiveTime_us;
extern volatile uint32_t g_semDelay_us;         // most recent measurement
extern volatile uint32_t g_maxSemDelay_us;      // running maximum

// ── Mutex blocking time (running max across all takers) ──────────────────
extern volatile uint32_t g_maxMutexBlock_us;

// ── CPU load via FreeRTOS idle hook ──────────────────────────────────────
extern volatile uint32_t g_idleCount;     // incremented in vApplicationIdleHook
extern uint32_t           g_idleBaseline; // counts / 5 s with near-zero load

// ── Per-task metrics instances ────────────────────────────────────────────
extern TaskMetrics_t g_mSensors;
extern TaskMetrics_t g_mProcess;
extern TaskMetrics_t g_mFeedback;
extern TaskMetrics_t g_mMonitor;
extern TaskMetrics_t g_mOled;

// ── Task handles for uxTaskGetStackHighWaterMark ──────────────────────────
extern TaskHandle_t g_hSensors;
extern TaskHandle_t g_hProcess;
extern TaskHandle_t g_hFeedback;
extern TaskHandle_t g_hMonitor;
extern TaskHandle_t g_hOled;
extern TaskHandle_t g_hMetrics;

// ── Inline helpers ────────────────────────────────────────────────────────

// Call at the TOP of each periodic task iteration (before any work).
// Updates jitter from the previous cycle and stamps the new cycle start.
inline void metrics_cycleStart(TaskMetrics_t* m) {
    uint32_t now = micros();
    if (m->lastCycleStart_us && m->period_us) {
        uint32_t actual  = now - m->lastCycleStart_us;
        uint32_t jitter  = (actual > m->period_us)
                           ? actual - m->period_us
                           : m->period_us - actual;
        if (jitter > m->maxJitter_us) m->maxJitter_us = jitter;
    }
    m->lastCycleStart_us = now;
}

// Call at the BOTTOM of each task iteration with measured execution time.
// Updates WCET and increments missed-deadline counter when applicable.
inline void metrics_cycleEnd(TaskMetrics_t* m, uint32_t exec_us) {
    if (exec_us > m->wcet_us) m->wcet_us = exec_us;
    if (m->deadline_us && exec_us > m->deadline_us) m->missedDeadlines++;
}

// Convenience: update global mutex block-time max.
inline void metrics_mutexBlock(uint32_t block_us) {
    if (block_us > g_maxMutexBlock_us) g_maxMutexBlock_us = block_us;
}

#endif
