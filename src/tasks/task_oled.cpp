#include <Arduino.h>
#include <Adafruit_SSD1306.h>
#include "shared_state.h"
#include "config.h"
#include "rtos_metrics.h"

extern Adafruit_SSD1306 display;

void TaskUpdateLCD(void *pv) {
    TickType_t lastWake      = xTaskGetTickCount();
    const TickType_t period  = pdMS_TO_TICKS(500);

    for (;;) {
        // ── Jitter: measure actual period against nominal 500 ms ──────
        metrics_cycleStart(&g_mOled);
        uint32_t t0 = micros();

        SensorData_t snap;
        bool     alert;
        uint8_t  flags;

        // ── Mutex blocking: measure time waiting for dataMutex ────────
        uint32_t mutexT0 = micros();
        if (xSemaphoreTake(dataMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            metrics_mutexBlock(micros() - mutexT0);
            snap  = g_shared;
            alert = g_alertActive;
            flags = g_alertFlags;
            xSemaphoreGive(dataMutex);
        } else {
            metrics_cycleEnd(&g_mOled, micros() - t0);
            vTaskDelayUntil(&lastWake, period);
            continue;
        }

        display.clearDisplay();
        display.setTextColor(SSD1306_WHITE);
        display.setTextSize(1);

        display.setCursor(0, 0);
        display.println("== GREENHOUSE ==");
        display.drawLine(0, 9, SCREEN_WIDTH - 1, 9, SSD1306_WHITE);

        display.setCursor(0, 13);
        display.printf("Soil:%4d %s", snap.soilRaw, soilLabel(snap.soilRaw));

        display.setCursor(0, 25);
        if (snap.dhtError) display.print("Temp:  -- ERR --");
        else               display.printf("Temp:  %.1f C", snap.tempC);

        display.setCursor(0, 37);
        if (snap.dhtError) display.print("Hum:   -- ERR --");
        else               display.printf("Hum:   %.0f %%", snap.humidity);

        if (alert) {
            display.fillRect(0, 50, SCREEN_WIDTH, 14, SSD1306_WHITE);
            display.setTextColor(SSD1306_BLACK);
            display.setCursor(2, 53);

            if      (flags & ALERT_SOIL_DRY)   display.print("! SOIL TOO DRY !");
            else if (flags & ALERT_TEMP_HIGH)  display.print("! TEMP TOO HIGH!");
            else if (flags & ALERT_HUMID_LOW)  display.print("! HUMIDITY LOW !");
            else if (flags & ALERT_WATER_LOW)  display.print("! WATER LOW    !");
            else                               display.print("!! ALERT !!");

            display.setTextColor(SSD1306_WHITE);
        } else {
            display.setCursor(0, 53);
            display.print("Status: OK");
        }

        display.display();

        // ── WCET / deadline ───────────────────────────────────────────
        metrics_cycleEnd(&g_mOled, micros() - t0);

        vTaskDelayUntil(&lastWake, period);
    }
}
