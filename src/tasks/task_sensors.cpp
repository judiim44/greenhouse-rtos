#include <Arduino.h>
#include <DHT.h>
#include "config.h"
#include "shared_state.h"
#include "rtos_metrics.h"

extern DHT dht;

void IRAM_ATTR floatSwitchISR() {
    g_isrCount++;
    g_waterLowLatched = true;
}

void TaskReadSensors(void *pv) {
    TickType_t lastWake      = xTaskGetTickCount();
    const TickType_t period  = pdMS_TO_TICKS(2000);

    for (;;) {
        // ── Jitter: measure actual period against nominal 2000 ms ──────
        metrics_cycleStart(&g_mSensors);
        uint32_t t0 = micros();

        // ── Read sensors ───────────────────────────────────────────────
        SensorData_t sample;
        sample.soilRaw   = analogRead(SOIL_PIN);
        sample.tempC     = dht.readTemperature();
        sample.humidity  = dht.readHumidity();
        sample.waterLow  = (digitalRead(FLOAT_SW_PIN) == LOW) || g_waterLowLatched;
        g_waterLowLatched = false;
        sample.dhtError  = isnan(sample.tempC) || isnan(sample.humidity);
        sample.timestampMs = millis();

        if (sample.dhtError) {
            sample.tempC    = 0.0f;
            sample.humidity = 0.0f;
        }

        // ── Queue latency: stamp the send time before enqueuing ────────
        // ProcessTask reads this timestamp immediately after xQueueReceive
        // to compute the end-to-end queue transfer latency.
        g_queueSendTime_us = micros();

        if (xQueueSend(sensorQueue, &sample, 0) != pdTRUE) {
            g_droppedSamples++;
        }

        // ── WCET / deadline ────────────────────────────────────────────
        metrics_cycleEnd(&g_mSensors, micros() - t0);

        vTaskDelayUntil(&lastWake, period);
    }
}
