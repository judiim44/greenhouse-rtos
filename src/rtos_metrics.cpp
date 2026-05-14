#include "rtos_metrics.h"

// ── Queue latency ─────────────────────────────────────────────────────────
volatile uint32_t g_queueSendTime_us   = 0;
volatile uint32_t g_queueLatency_us    = 0;
volatile uint32_t g_maxQueueLatency_us = 0;

// ── Semaphore wake delay ──────────────────────────────────────────────────
volatile uint32_t g_semGiveTime_us = 0;
volatile uint32_t g_semDelay_us    = 0;
volatile uint32_t g_maxSemDelay_us = 0;

// ── Mutex block time ──────────────────────────────────────────────────────
volatile uint32_t g_maxMutexBlock_us = 0;

// ── CPU load ──────────────────────────────────────────────────────────────
volatile uint32_t g_idleCount    = 0;
uint32_t          g_idleBaseline = 1; // avoids divide-by-zero before calibration

// ── Per-task metrics (name, wcet, jitter, missed, deadline_us, period_us, lastStart)
//    Deadlines are set conservatively at 90 % of the nominal period.
TaskMetrics_t g_mSensors  = { "SensorTask",   0, 0, 0, 1800000UL, 2000000UL, 0 };
TaskMetrics_t g_mProcess  = { "ProcessTask",  0, 0, 0, 1500000UL, 0,         0 };
TaskMetrics_t g_mFeedback = { "FeedbackTask", 0, 0, 0,  600000UL, 0,         0 };
TaskMetrics_t g_mMonitor  = { "MonitorTask",  0, 0, 0, 9000000UL, 10000000UL,0 };
TaskMetrics_t g_mOled     = { "OledTask",     0, 0, 0,  450000UL,  500000UL, 0 };

// ── Task handles ──────────────────────────────────────────────────────────
TaskHandle_t g_hSensors  = NULL;
TaskHandle_t g_hProcess  = NULL;
TaskHandle_t g_hFeedback = NULL;
TaskHandle_t g_hMonitor  = NULL;
TaskHandle_t g_hOled     = NULL;
TaskHandle_t g_hMetrics  = NULL;

// ── FreeRTOS idle hook ────────────────────────────────────────────────────
// vApplicationIdleHook is a weak symbol in ESP-IDF FreeRTOS; overriding it
// here gives us a free-running idle counter for CPU load estimation.
// ESP32 has one idle task per core, so this is called from both cores.
extern "C" void vApplicationIdleHook(void) {
    g_idleCount++;
}
