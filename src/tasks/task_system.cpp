#include <Arduino.h>
#include "shared_state.h"
#include "config.h"
#include "rtos_metrics.h"

void TaskFeedback(void *pv) {
    for (;;) {
        if (xSemaphoreTake(alertSemaphore, pdMS_TO_TICKS(1000)) == pdTRUE) {
            uint32_t t0 = micros();

            // ── Semaphore wake-up delay: delta from when ProcessTask gave ─
            // the semaphore to when this task actually woke and ran here.
            if (g_semGiveTime_us > 0) {
                uint32_t delay = micros() - g_semGiveTime_us;
                g_semDelay_us  = delay;
                if (delay > g_maxSemDelay_us) g_maxSemDelay_us = delay;
            }

            for (int i = 0; i < 3; i++) {
                digitalWrite(BUZZER_PIN, HIGH);
                digitalWrite(STATUS_LED, HIGH);
                vTaskDelay(pdMS_TO_TICKS(200));
                digitalWrite(BUZZER_PIN, LOW);
                digitalWrite(STATUS_LED, LOW);
                vTaskDelay(pdMS_TO_TICKS(150));
            }

            // ── WCET / deadline (covers the full buzzer response) ──────
            metrics_cycleEnd(&g_mFeedback, micros() - t0);
        }
    }
}

void TaskMonitor(void *pv) {
    TickType_t lastWake     = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(10000);

    for (;;) {
        // ── Jitter: measure actual period against nominal 10 000 ms ───
        metrics_cycleStart(&g_mMonitor);
        uint32_t t0 = micros();

        UBaseType_t queueDepth = uxQueueMessagesWaiting(sensorQueue);
        safePrint("[Monitor] heap=" + String(esp_get_free_heap_size()) +
                  " queue=" + String((uint32_t)queueDepth) +
                  " dropped=" + String(g_droppedSamples) +
                  " alerts=" + String(g_alertCount) +
                  " isr=" + String(g_isrCount) +
                  " uptime=" + formatUptime(millis() - g_bootTimeMs));

        // ── WCET / deadline ───────────────────────────────────────────
        metrics_cycleEnd(&g_mMonitor, micros() - t0);

        vTaskDelayUntil(&lastWake, period);
    }
}
