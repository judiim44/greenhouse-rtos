#include <Arduino.h>
#include "rtos_metrics.h"
#include "shared_state.h"

// Prints a full RTOS timing report to Serial every 5 seconds.
// Runs on core 0 at low priority so it never disturbs real-time tasks.
void TaskMetrics(void *pv) {
    const TickType_t period = pdMS_TO_TICKS(5000);
    TickType_t lastWake     = xTaskGetTickCount();
    bool baselineSet        = false;
    uint32_t cycle          = 0;

    for (;;) {
        vTaskDelayUntil(&lastWake, period);

        // ── CPU load: snapshot idle counter, then reset for next window ──
        uint32_t idleSnap = g_idleCount;
        g_idleCount = 0;

        // First snapshot becomes the baseline (system barely loaded yet).
        if (!baselineSet && idleSnap > 0) {
            g_idleBaseline = idleSnap;
            baselineSet    = true;
        }

        float loadPct = 100.0f * (1.0f - (float)idleSnap / (float)g_idleBaseline);
        if (loadPct < 0.0f)    loadPct = 0.0f;
        if (loadPct > 100.0f)  loadPct = 100.0f;

        // ── Print report under serialMutex so output isn't interleaved ───
        if (xSemaphoreTake(serialMutex, pdMS_TO_TICKS(300)) != pdTRUE) {
            cycle++;
            continue;
        }

        Serial.println(F("\r\n╔══════════════ RTOS TIMING REPORT ════════════════╗"));
        Serial.printf( "║  Cycle %-4lu   Uptime: %s\r\n",
            (unsigned long)cycle,
            formatUptime(millis() - g_bootTimeMs).c_str());

        // ── WCET ─────────────────────────────────────────────────────────
        Serial.println(F("╠══════════ WCET (worst-case exec time) ═══════════╣"));
        Serial.printf("  %-13s  %7lu us\r\n", g_mSensors.name,  (unsigned long)g_mSensors.wcet_us);
        Serial.printf("  %-13s  %7lu us\r\n", g_mProcess.name,  (unsigned long)g_mProcess.wcet_us);
        Serial.printf("  %-13s  %7lu us\r\n", g_mFeedback.name, (unsigned long)g_mFeedback.wcet_us);
        Serial.printf("  %-13s  %7lu us\r\n", g_mMonitor.name,  (unsigned long)g_mMonitor.wcet_us);
        Serial.printf("  %-13s  %7lu us\r\n", g_mOled.name,     (unsigned long)g_mOled.wcet_us);

        // ── Jitter ───────────────────────────────────────────────────────
        Serial.println(F("╠══════════ Period jitter (max deviation) ══════════╣"));
        Serial.printf("  %-13s  %7lu us  (nominal 2000 ms)\r\n",
            g_mSensors.name, (unsigned long)g_mSensors.maxJitter_us);
        Serial.printf("  %-13s  %7lu us  (nominal  500 ms)\r\n",
            g_mOled.name,    (unsigned long)g_mOled.maxJitter_us);
        Serial.printf("  %-13s  %7lu us  (nominal 10000 ms)\r\n",
            g_mMonitor.name, (unsigned long)g_mMonitor.maxJitter_us);

        // ── Queue latency ─────────────────────────────────────────────────
        Serial.println(F("╠══════════ Queue latency (send → receive) ══════════╣"));
        Serial.printf("  Last : %lu us    Max: %lu us\r\n",
            (unsigned long)g_queueLatency_us, (unsigned long)g_maxQueueLatency_us);

        // ── Semaphore wake delay ──────────────────────────────────────────
        Serial.println(F("╠══════════ Semaphore wake-up delay ════════════════╣"));
        Serial.printf("  Last : %lu us    Max: %lu us\r\n",
            (unsigned long)g_semDelay_us, (unsigned long)g_maxSemDelay_us);

        // ── Mutex blocking ────────────────────────────────────────────────
        Serial.println(F("╠══════════ Mutex blocking time (max) ══════════════╣"));
        Serial.printf("  Max  : %lu us\r\n", (unsigned long)g_maxMutexBlock_us);

        // ── Missed deadlines ──────────────────────────────────────────────
        Serial.println(F("╠══════════ Missed deadlines ════════════════════════╣"));
        Serial.printf("  %-13s  deadline %4lu ms : %lu missed\r\n",
            g_mSensors.name,  g_mSensors.deadline_us  / 1000UL, (unsigned long)g_mSensors.missedDeadlines);
        Serial.printf("  %-13s  deadline %4lu ms : %lu missed\r\n",
            g_mProcess.name,  g_mProcess.deadline_us  / 1000UL, (unsigned long)g_mProcess.missedDeadlines);
        Serial.printf("  %-13s  deadline %4lu ms : %lu missed\r\n",
            g_mFeedback.name, g_mFeedback.deadline_us / 1000UL, (unsigned long)g_mFeedback.missedDeadlines);
        Serial.printf("  %-13s  deadline %4lu ms : %lu missed\r\n",
            g_mMonitor.name,  g_mMonitor.deadline_us  / 1000UL, (unsigned long)g_mMonitor.missedDeadlines);
        Serial.printf("  %-13s  deadline %4lu ms : %lu missed\r\n",
            g_mOled.name,     g_mOled.deadline_us     / 1000UL, (unsigned long)g_mOled.missedDeadlines);

        // ── CPU load ──────────────────────────────────────────────────────
        Serial.println(F("╠══════════ CPU load estimate ═══════════════════════╣"));
        Serial.printf("  %.1f %%  (idle=%lu  baseline=%lu  /5 s window)\r\n",
            loadPct, (unsigned long)idleSnap, (unsigned long)g_idleBaseline);

        // ── Stack high water marks ────────────────────────────────────────
        Serial.println(F("╠══════════ Stack high water marks ═════════════════╣"));
        if (g_hSensors)  Serial.printf("  %-13s  %u words free\r\n",
                             g_mSensors.name,  uxTaskGetStackHighWaterMark(g_hSensors));
        if (g_hProcess)  Serial.printf("  %-13s  %u words free\r\n",
                             g_mProcess.name,  uxTaskGetStackHighWaterMark(g_hProcess));
        if (g_hFeedback) Serial.printf("  %-13s  %u words free\r\n",
                             g_mFeedback.name, uxTaskGetStackHighWaterMark(g_hFeedback));
        if (g_hMonitor)  Serial.printf("  %-13s  %u words free\r\n",
                             g_mMonitor.name,  uxTaskGetStackHighWaterMark(g_hMonitor));
        if (g_hOled)     Serial.printf("  %-13s  %u words free\r\n",
                             g_mOled.name,     uxTaskGetStackHighWaterMark(g_hOled));
        if (g_hMetrics)  Serial.printf("  %-13s  %u words free\r\n",
                             "MetricsTask",    uxTaskGetStackHighWaterMark(g_hMetrics));

        Serial.println(F("╚══════════════════════════════════════════════════╝\r\n"));
        xSemaphoreGive(serialMutex);
        cycle++;
    }
}
