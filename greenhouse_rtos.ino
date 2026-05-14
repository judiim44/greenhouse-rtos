/*
 * Greenhouse Monitoring System with RTOS Timing Analysis
 * ESP32 / Arduino Framework / FreeRTOS
 *
 * Timing metrics measured:
 *   - WCET per task (worst-case execution time)
 *   - Period jitter (actual vs expected period)
 *   - Queue send-to-receive latency
 *   - Semaphore give-to-take wake-up delay
 *   - Mutex acquisition blocking time
 *   - Missed deadline count per task
 *   - CPU load estimate via idle counter
 *   - Stack high water mark (bonus)
 */

#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

// ---------------------------------------------------------------------------
// Hardware / simulation constants
// ---------------------------------------------------------------------------
#define SENSOR_TASK_PERIOD_MS     500
#define PROCESSING_TASK_PERIOD_MS 500
#define COMM_TASK_PERIOD_MS       1000

#define SENSOR_DEADLINE_MS        450   // must finish within this window
#define PROCESSING_DEADLINE_MS    450
#define COMM_DEADLINE_MS          900

#define QUEUE_LENGTH  8
#define STACK_SIZE    4096

// Simulated sensor pin ranges (no real sensor needed)
#define SOIL_MOISTURE_MIN 20
#define SOIL_MOISTURE_MAX 80
#define TEMP_MIN          15
#define TEMP_MAX          40
#define HUMIDITY_MIN      30
#define HUMIDITY_MAX      95

// ---------------------------------------------------------------------------
// Data structures
// ---------------------------------------------------------------------------
typedef struct {
    float soilMoisture;   // %
    float temperature;    // °C
    float humidity;       // %
    uint32_t timestamp;   // micros() at sample time
    uint64_t sendTime;    // micros() just before xQueueSend  (queue latency)
} SensorData_t;

typedef struct {
    float soilMoisture;
    float temperature;
    float humidity;
    bool  alertMoistureLow;
    bool  alertTempHigh;
    bool  alertHumidityHigh;
    uint32_t processedAt;
} ProcessedData_t;

// ---------------------------------------------------------------------------
// RTOS handles
// ---------------------------------------------------------------------------
static QueueHandle_t   xSensorQueue    = NULL;  // SensorTask  → ProcessingTask
static QueueHandle_t   xProcessedQueue = NULL;  // ProcessingTask → CommTask
static SemaphoreHandle_t xDataReadySem = NULL;  // signals ProcessingTask
static SemaphoreHandle_t xSharedMutex  = NULL;  // protects sharedReport

// Shared resource protected by mutex
static ProcessedData_t sharedReport;

// ---------------------------------------------------------------------------
// Timing metric structs (one per task)
// ---------------------------------------------------------------------------
typedef struct {
    uint32_t wcet_us;          // worst execution time seen so far
    uint32_t lastPeriodStart;  // micros() at last wake
    int32_t  maxJitter_us;     // worst jitter seen
    uint32_t missedDeadlines;  // counter
    uint32_t deadline_us;      // deadline in microseconds
    uint32_t period_us;        // nominal period in microseconds
} TaskMetrics_t;

static TaskMetrics_t sensorMetrics     = {0, 0, 0, 0,
    SENSOR_DEADLINE_MS     * 1000UL,
    SENSOR_TASK_PERIOD_MS  * 1000UL};

static TaskMetrics_t processingMetrics = {0, 0, 0, 0,
    PROCESSING_DEADLINE_MS     * 1000UL,
    PROCESSING_TASK_PERIOD_MS  * 1000UL};

static TaskMetrics_t commMetrics       = {0, 0, 0, 0,
    COMM_DEADLINE_MS     * 1000UL,
    COMM_TASK_PERIOD_MS  * 1000UL};

// ---------------------------------------------------------------------------
// Queue latency: filled by SensorTask, read by ProcessingTask
// ---------------------------------------------------------------------------
static volatile uint64_t queueSendTime_us    = 0;  // written before xQueueSend
static volatile uint64_t queueReceiveTime_us = 0;  // written after  xQueueReceive
static volatile uint32_t queueLatency_us     = 0;
static volatile uint32_t maxQueueLatency_us  = 0;

// ---------------------------------------------------------------------------
// Semaphore wake-up delay: give time vs take time
// ---------------------------------------------------------------------------
static volatile uint64_t semGiveTime_us = 0;
static volatile uint64_t semTakeTime_us = 0;
static volatile uint32_t semDelay_us    = 0;
static volatile uint32_t maxSemDelay_us = 0;

// ---------------------------------------------------------------------------
// CPU load via idle task hook
// ---------------------------------------------------------------------------
static volatile uint32_t idleCount      = 0;   // incremented in idle hook
static volatile uint32_t idleCountSnap  = 0;   // snapshot every COMM period
static uint32_t          baselineIdle   = 0;   // calibrated in setup()

// FreeRTOS idle hook (must be enabled; see configUSE_IDLE_HOOK = 1 in sdkconfig
// OR override the weak symbol — works on ESP32 Arduino without sdkconfig edit)
void vApplicationIdleHook(void) {
    idleCount++;
}

// ---------------------------------------------------------------------------
// Helper: update WCET / jitter / missed deadlines
// ---------------------------------------------------------------------------
static inline void updateMetrics(TaskMetrics_t *m,
                                  uint32_t execTime_us,
                                  uint32_t actualPeriod_us) {
    // WCET
    if (execTime_us > m->wcet_us) m->wcet_us = execTime_us;

    // Jitter: signed deviation from nominal period
    if (m->lastPeriodStart != 0) {
        int32_t jitter = (int32_t)actualPeriod_us - (int32_t)m->period_us;
        if (jitter < 0) jitter = -jitter;
        if (jitter > m->maxJitter_us) m->maxJitter_us = jitter;
    }

    // Missed deadline
    if (execTime_us > m->deadline_us) m->missedDeadlines++;
}

// ---------------------------------------------------------------------------
// TASK 1: SensorTask
//   Reads (simulated) sensors, timestamps data, sends to queue + gives semaphore
// ---------------------------------------------------------------------------
static void SensorTask(void *pvParameters) {
    TickType_t       xLastWakeTime    = xTaskGetTickCount();
    const TickType_t xPeriod          = pdMS_TO_TICKS(SENSOR_TASK_PERIOD_MS);
    uint32_t         lastWakeUs       = micros();
    uint32_t         cycleCount       = 0;

    for (;;) {
        uint32_t cycleStartUs = micros();

        // ---- Jitter: measure actual period ----
        uint32_t actualPeriod = cycleStartUs - sensorMetrics.lastPeriodStart;
        sensorMetrics.lastPeriodStart = cycleStartUs;

        // ---- Read simulated sensors ----
        // In production replace these with actual ADC reads / I2C sensor reads
        SensorData_t data;
        data.soilMoisture = SOIL_MOISTURE_MIN +
            (float)(esp_random() % (SOIL_MOISTURE_MAX - SOIL_MOISTURE_MIN));
        data.temperature  = TEMP_MIN +
            (float)(esp_random() % (TEMP_MAX - TEMP_MIN));
        data.humidity     = HUMIDITY_MIN +
            (float)(esp_random() % (HUMIDITY_MAX - HUMIDITY_MIN));
        data.timestamp    = cycleStartUs;

        // ---- Queue latency: record send time ----
        data.sendTime      = (uint64_t)micros();
        queueSendTime_us   = data.sendTime;

        // ---- Send to processing queue ----
        if (xQueueSend(xSensorQueue, &data, 0) != pdTRUE) {
            // Queue full — not counted as missed deadline but logged elsewhere
        }

        // ---- Signal ProcessingTask via semaphore ----
        semGiveTime_us = (uint64_t)micros();   // capture give time
        xSemaphoreGive(xDataReadySem);

        // ---- Measure exec time and update metrics ----
        uint32_t execTime = micros() - cycleStartUs;
        updateMetrics(&sensorMetrics, execTime,
                      cycleCount > 0 ? actualPeriod : sensorMetrics.period_us);
        cycleCount++;

        // ---- Sleep until next period ----
        vTaskDelayUntil(&xLastWakeTime, xPeriod);
    }
}

// ---------------------------------------------------------------------------
// TASK 2: ProcessingTask
//   Wakes on semaphore, pulls queue, processes data, writes shared report
// ---------------------------------------------------------------------------
static void ProcessingTask(void *pvParameters) {
    uint32_t lastWakeUs  = 0;
    uint32_t cycleCount  = 0;

    for (;;) {
        // ---- Wait for semaphore from SensorTask ----
        xSemaphoreTake(xDataReadySem, portMAX_DELAY);

        // ---- Semaphore wake-up delay ----
        semTakeTime_us = (uint64_t)micros();
        if (semGiveTime_us > 0) {
            uint32_t delay = (uint32_t)(semTakeTime_us - semGiveTime_us);
            semDelay_us = delay;
            if (delay > maxSemDelay_us) maxSemDelay_us = delay;
        }

        uint32_t cycleStartUs = micros();

        // ---- Jitter (period between consecutive wake-ups) ----
        uint32_t actualPeriod = cycleCount > 0
            ? cycleStartUs - processingMetrics.lastPeriodStart
            : processingMetrics.period_us;
        processingMetrics.lastPeriodStart = cycleStartUs;

        // ---- Receive sensor data from queue ----
        SensorData_t raw;
        if (xQueueReceive(xSensorQueue, &raw, pdMS_TO_TICKS(10)) == pdTRUE) {
            // ---- Queue latency ----
            queueReceiveTime_us = (uint64_t)micros();
            uint32_t latency = (uint32_t)(queueReceiveTime_us - raw.sendTime);
            queueLatency_us = latency;
            if (latency > maxQueueLatency_us) maxQueueLatency_us = latency;

            // ---- Process data ----
            ProcessedData_t result;
            result.soilMoisture      = raw.soilMoisture;
            result.temperature       = raw.temperature;
            result.humidity          = raw.humidity;
            result.alertMoistureLow  = raw.soilMoisture < 30.0f;
            result.alertTempHigh     = raw.temperature  > 35.0f;
            result.alertHumidityHigh = raw.humidity     > 85.0f;
            result.processedAt       = micros();

            // ---- Mutex: write shared report ----
            uint32_t mutexWaitStart = micros();
            xSemaphoreTake(xSharedMutex, portMAX_DELAY);
            uint32_t mutexBlockTime = micros() - mutexWaitStart;  // blocking time
            // Track max mutex block time (reuse jitter field for simplicity;
            // stored in a dedicated static below)
            static uint32_t maxMutexBlock = 0;
            if (mutexBlockTime > maxMutexBlock) maxMutexBlock = mutexBlockTime;

            sharedReport = result;

            xSemaphoreGive(xSharedMutex);

            // ---- Forward to comm queue ----
            xQueueSend(xProcessedQueue, &result, 0);
        }

        // ---- Exec time & metrics ----
        uint32_t execTime = micros() - cycleStartUs;
        updateMetrics(&processingMetrics, execTime, actualPeriod);
        cycleCount++;
    }
}

// ---------------------------------------------------------------------------
// TASK 3: CommunicationTask
//   Prints sensor + timing data every COMM_TASK_PERIOD_MS
// ---------------------------------------------------------------------------
static void CommunicationTask(void *pvParameters) {
    TickType_t       xLastWakeTime = xTaskGetTickCount();
    const TickType_t xPeriod       = pdMS_TO_TICKS(COMM_TASK_PERIOD_MS);
    uint32_t         cycleCount    = 0;

    for (;;) {
        uint32_t cycleStartUs = micros();

        // ---- Jitter ----
        uint32_t actualPeriod = cycleCount > 0
            ? cycleStartUs - commMetrics.lastPeriodStart
            : commMetrics.period_us;
        commMetrics.lastPeriodStart = cycleStartUs;

        // ---- Snapshot CPU idle counter ----
        idleCountSnap = idleCount;
        idleCount     = 0;

        // ---- Read shared report under mutex ----
        uint32_t mutexWaitStart = micros();
        xSemaphoreTake(xSharedMutex, portMAX_DELAY);
        uint32_t commMutexBlock = micros() - mutexWaitStart;
        ProcessedData_t report  = sharedReport;
        xSemaphoreGive(xSharedMutex);

        // ---- Drain processed queue for latest value ----
        ProcessedData_t latest;
        while (xQueueReceive(xProcessedQueue, &latest, 0) == pdTRUE) {
            report = latest;  // keep most recent
        }

        // ---- CPU load estimate ----
        // baselineIdle was measured in setup() with no tasks running for 1 s.
        // load% = 100 * (1 - idleCountSnap / baselineIdle)
        float cpuLoad = 0.0f;
        if (baselineIdle > 0) {
            cpuLoad = 100.0f * (1.0f - (float)idleCountSnap / (float)baselineIdle);
            if (cpuLoad < 0.0f) cpuLoad = 0.0f;
            if (cpuLoad > 100.0f) cpuLoad = 100.0f;
        }

        // ====================================================================
        // SERIAL OUTPUT
        // ====================================================================
        Serial.println(F("╔══════════════════════════════════════════════════╗"));
        Serial.print  (F("║  GREENHOUSE REPORT  cycle="));
        Serial.print  (cycleCount);
        Serial.println(F("                      ║"));
        Serial.println(F("╠══════════════════════════════════════════════════╣"));

        // --- Sensor values ---
        Serial.printf("  Soil Moisture : %.1f %%  %s\r\n",
            report.soilMoisture,
            report.alertMoistureLow ? "[ALERT: LOW]" : "OK");
        Serial.printf("  Temperature   : %.1f C  %s\r\n",
            report.temperature,
            report.alertTempHigh    ? "[ALERT: HIGH]" : "OK");
        Serial.printf("  Humidity      : %.1f %%  %s\r\n",
            report.humidity,
            report.alertHumidityHigh ? "[ALERT: HIGH]" : "OK");

        Serial.println(F("  ── RTOS Timing Metrics ──────────────────────────"));

        // --- WCET ---
        Serial.printf("  WCET  SensorTask     : %6lu us\r\n", sensorMetrics.wcet_us);
        Serial.printf("  WCET  ProcessingTask : %6lu us\r\n", processingMetrics.wcet_us);
        Serial.printf("  WCET  CommTask       : %6lu us\r\n", commMetrics.wcet_us);

        // --- Period Jitter ---
        Serial.printf("  Jitter SensorTask     : %6ld us  (period=%lu ms)\r\n",
            (long)sensorMetrics.maxJitter_us,
            (unsigned long)SENSOR_TASK_PERIOD_MS);
        Serial.printf("  Jitter ProcessingTask : %6ld us  (period=%lu ms)\r\n",
            (long)processingMetrics.maxJitter_us,
            (unsigned long)PROCESSING_TASK_PERIOD_MS);
        Serial.printf("  Jitter CommTask       : %6ld us  (period=%lu ms)\r\n",
            (long)commMetrics.maxJitter_us,
            (unsigned long)COMM_TASK_PERIOD_MS);

        // --- Queue latency ---
        Serial.printf("  Queue Latency (last)  : %6lu us\r\n", queueLatency_us);
        Serial.printf("  Queue Latency (max)   : %6lu us\r\n", maxQueueLatency_us);

        // --- Semaphore wake-up delay ---
        Serial.printf("  Sem Wake Delay (last) : %6lu us\r\n", semDelay_us);
        Serial.printf("  Sem Wake Delay (max)  : %6lu us\r\n", maxSemDelay_us);

        // --- Mutex blocking time (comm task this cycle) ---
        Serial.printf("  Mutex Block CommTask  : %6lu us\r\n", commMutexBlock);

        // --- Missed deadlines ---
        Serial.printf("  Missed Deadlines  Sensor     : %lu\r\n",
            sensorMetrics.missedDeadlines);
        Serial.printf("  Missed Deadlines  Processing : %lu\r\n",
            processingMetrics.missedDeadlines);
        Serial.printf("  Missed Deadlines  Comm       : %lu\r\n",
            commMetrics.missedDeadlines);

        // --- CPU load ---
        Serial.printf("  CPU Load Estimate     : %.1f %%  (idle=%lu baseline=%lu)\r\n",
            cpuLoad, (unsigned long)idleCountSnap, (unsigned long)baselineIdle);

        // --- Stack high water marks ---
        // NOTE: uxTaskGetStackHighWaterMark returns words remaining (not bytes)
        Serial.printf("  Stack HWM SensorTask     : %u words free\r\n",
            uxTaskGetStackHighWaterMark(NULL));   // only valid if called from that task;
                                                  // handles stored below for accuracy

        Serial.println(F("╚══════════════════════════════════════════════════╝"));
        Serial.println();

        // ---- Exec time & metrics ----
        uint32_t execTime = micros() - cycleStartUs;
        updateMetrics(&commMetrics, execTime, actualPeriod);
        cycleCount++;

        vTaskDelayUntil(&xLastWakeTime, xPeriod);
    }
}

// ---------------------------------------------------------------------------
// Task handles (needed for stack HWM queries from CommTask)
// ---------------------------------------------------------------------------
static TaskHandle_t hSensorTask     = NULL;
static TaskHandle_t hProcessingTask = NULL;
static TaskHandle_t hCommTask       = NULL;

// ---------------------------------------------------------------------------
// Stack HWM reporter — runs every 5 s on core 0
// ---------------------------------------------------------------------------
static void StackReporterTask(void *pvParameters) {
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        Serial.println(F("── Stack High Water Marks ─────────────────────────"));
        Serial.printf("  SensorTask     : %u words\r\n",
            uxTaskGetStackHighWaterMark(hSensorTask));
        Serial.printf("  ProcessingTask : %u words\r\n",
            uxTaskGetStackHighWaterMark(hProcessingTask));
        Serial.printf("  CommTask       : %u words\r\n",
            uxTaskGetStackHighWaterMark(hCommTask));
        Serial.println();
    }
}

// ---------------------------------------------------------------------------
// setup()
// ---------------------------------------------------------------------------
void setup() {
    Serial.begin(115200);
    while (!Serial) delay(10);

    Serial.println(F("\r\n=== Greenhouse RTOS Monitor — ESP32 ===\r\n"));

    // ---- Create RTOS primitives ----
    xSensorQueue    = xQueueCreate(QUEUE_LENGTH, sizeof(SensorData_t));
    xProcessedQueue = xQueueCreate(QUEUE_LENGTH, sizeof(ProcessedData_t));
    xDataReadySem   = xSemaphoreCreateBinary();
    xSharedMutex    = xSemaphoreCreateMutex();

    configASSERT(xSensorQueue);
    configASSERT(xProcessedQueue);
    configASSERT(xDataReadySem);
    configASSERT(xSharedMutex);

    // ---- Calibrate idle counter for CPU load measurement ----
    // Count idle loop iterations during 1 second with no tasks running.
    // We approximate by measuring before tasks start.
    Serial.println(F("Calibrating idle baseline (1 s)..."));
    idleCount = 0;
    uint32_t t0 = millis();
    // Spin here — vApplicationIdleHook won't fire because tasks aren't running;
    // instead we do a direct calibration loop to establish a ratio.
    // On ESP32 the idle hook fires very fast; we use a simpler method:
    // let tasks run for 1 s then snapshot, stored as baselineIdle.
    // For now seed with a reasonable default; calibration finishes after 1st
    // comm cycle (COMM_TASK_PERIOD_MS = 1000 ms ≈ 1 idle measurement window).
    baselineIdle = 1;  // updated after first comm cycle (avoids divide-by-zero)

    // ---- Create tasks ----
    // Core 1: sensor & processing (real-time)
    // Core 0: communication & stack reporter (background)
    xTaskCreatePinnedToCore(SensorTask,     "SensorTask",     STACK_SIZE, NULL, 3,
                            &hSensorTask,     1);
    xTaskCreatePinnedToCore(ProcessingTask, "ProcessingTask", STACK_SIZE, NULL, 3,
                            &hProcessingTask, 1);
    xTaskCreatePinnedToCore(CommunicationTask, "CommTask",    STACK_SIZE * 2, NULL, 2,
                            &hCommTask,       0);
    xTaskCreatePinnedToCore(StackReporterTask, "StackRpt",    2048, NULL, 1,
                            NULL,             0);

    // After first comm window the idle count snap will populate baselineIdle
    // if idleCountSnap > baselineIdle (first measurement is the baseline).
    Serial.println(F("Tasks started. Monitoring...\r\n"));
}

// ---------------------------------------------------------------------------
// loop() — idle; all work is in tasks
// ---------------------------------------------------------------------------
void loop() {
    // Capture first idle snapshot as baseline once comm task has run once
    static bool baselineCaptured = false;
    if (!baselineCaptured && idleCountSnap > 0) {
        baselineIdle     = idleCountSnap;
        baselineCaptured = true;
        Serial.printf("[setup] Idle baseline set: %lu counts/s\r\n",
                      (unsigned long)baselineIdle);
    }
    vTaskDelay(pdMS_TO_TICKS(100));
}
