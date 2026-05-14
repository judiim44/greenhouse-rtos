#include <Arduino.h>
#include "shared_state.h"
#include "config.h"
#include "rtos_metrics.h"

void TaskProcess(void *pv) {
    SensorData_t received;

    for (;;) {
        // Block until a sample arrives (up to 3 s).
        // t0 is stamped AFTER the wait so the queue-block time is excluded
        // from WCET — we only measure actual processing work.
        if (xQueueReceive(sensorQueue, &received, pdMS_TO_TICKS(3000)) == pdTRUE) {
            uint32_t t0 = micros();

            // ── Queue latency: delta from SensorTask's stamped send time ─
            uint32_t latency = micros() - g_queueSendTime_us;
            g_queueLatency_us = latency;
            if (latency > g_maxQueueLatency_us) g_maxQueueLatency_us = latency;

            uint8_t flags  = computeAlertFlags(received);
            bool    alert  = (flags != ALERT_NONE);
            bool    wasAlertBefore = false;

            // ── Mutex blocking: measure time spent waiting for dataMutex ─
            uint32_t mutexT0 = micros();
            if (xSemaphoreTake(dataMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
                metrics_mutexBlock(micros() - mutexT0);

                wasAlertBefore = g_alertActive;
                g_shared       = received;
                g_alertActive  = alert;
                g_alertFlags   = flags;

                g_history[g_historyHead] = received;
                g_historyHead = (g_historyHead + 1) % HISTORY_SIZE;
                if (g_historyCount < HISTORY_SIZE) g_historyCount++;

                if (alert && !wasAlertBefore) g_alertCount++;
                xSemaphoreGive(dataMutex);
            }

            if (alert && !wasAlertBefore) {
                // ── Semaphore give: stamp time so FeedbackTask can measure
                // how long it takes to wake up after this signal is raised.
                g_semGiveTime_us = micros();
                xSemaphoreGive(alertSemaphore);
                safePrint("[Process] ALERT flags=0x" + String(flags, HEX));
            }
            if (!alert && wasAlertBefore) {
                safePrint("[Process] Alert cleared.");
            }

            safePrint("[Sensors] soil=" + String(received.soilRaw) +
                      " T=" + String(received.tempC, 1) +
                      "C H=" + String(received.humidity, 0) +
                      "% water=" + String(received.waterLow ? "LOW" : "ok") +
                      " alert=" + String(alert ? "YES" : "no"));

            // ── WCET / deadline ────────────────────────────────────────
            metrics_cycleEnd(&g_mProcess, micros() - t0);

        } else {
            safePrint("[Process] WARN: no sensor data for 3s");
        }
    }
}
