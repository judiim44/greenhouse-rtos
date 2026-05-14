#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

#if __has_include(<FreeRTOS.h>)
#include <FreeRTOS.h>
#elif __has_include(<freertos/FreeRTOS.h>)
#include <freertos/FreeRTOS.h>
#endif

#include "config.h"
#include "shared_state.h"
#include "rtos_metrics.h"
#include "tasks.h"

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
DHT dht(DHT_PIN, DHT_TYPE);

void setup()
{
    Serial.begin(115200);
    delay(500);

#ifdef WOKWI_SIM
    Serial.println(F("\n=== SMART GREENHOUSE (WOKWI SIMULATION) ==="));
    Serial.println(F("Telegram task DISABLED — no real WiFi in simulation."));
#else
    Serial.println(F("\n=== SMART GREENHOUSE BOOTING (MODULAR) ==="));
#endif

    pinMode(FLOAT_SW_PIN, INPUT_PULLUP);
    pinMode(BUZZER_PIN,   OUTPUT);
    pinMode(STATUS_LED,   OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);
    digitalWrite(STATUS_LED, LOW);

    Wire.begin(21, 22);
    if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
        Serial.println(F("ERROR: SSD1306 not found"));
        while (true) {
            digitalWrite(STATUS_LED, !digitalRead(STATUS_LED));
            delay(200);
        }
    }

    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(1);
    display.setCursor(15, 20);
    display.println("GREENHOUSE");
    display.setCursor(25, 35);
    display.println("Starting...");
    display.display();
    delay(1500);

    dht.begin();
    Serial.println(F("DHT22 OK"));

    sensorQueue    = xQueueCreate(10, sizeof(SensorData_t));
    dataMutex      = xSemaphoreCreateMutex();
    alertSemaphore = xSemaphoreCreateBinary();
    serialMutex    = xSemaphoreCreateMutex();

    if (!sensorQueue || !dataMutex || !alertSemaphore || !serialMutex) {
        Serial.println(F("FATAL: RTOS primitive creation failed"));
        while (true) delay(1000);
    }
    Serial.println(F("RTOS primitives OK"));

    attachInterrupt(digitalPinToInterrupt(FLOAT_SW_PIN), floatSwitchISR, FALLING);
    Serial.println("ISR attached on GPIO " + String(FLOAT_SW_PIN));

    g_bootTimeMs = millis();

    // ── Create tasks, saving handles for stack-HWM queries ────────────────
    // Core 1 — real-time tasks (sensor, processing, OLED, feedback)
    xTaskCreatePinnedToCore(TaskReadSensors, "SensorTask",  4096, NULL, 2, &g_hSensors,  1);
    xTaskCreatePinnedToCore(TaskProcess,     "ProcessTask", 4096, NULL, 3, &g_hProcess,  1);
    xTaskCreatePinnedToCore(TaskUpdateLCD,   "OledTask",    4096, NULL, 2, &g_hOled,     1);
    xTaskCreatePinnedToCore(TaskFeedback,    "FeedbackTask",2048, NULL, 4, &g_hFeedback, 1);

    // Core 0 — background tasks (monitor, metrics reporter)
    xTaskCreatePinnedToCore(TaskMonitor,     "MonitorTask", 3072, NULL, 1, &g_hMonitor, 0);
    xTaskCreatePinnedToCore(TaskMetrics,     "MetricsTask", 4096, NULL, 1, &g_hMetrics, 0);

    // Telegram requires real internet — disabled in Wokwi simulation
#ifndef WOKWI_SIM
    xTaskCreatePinnedToCore(TaskTelegram, "Telegram", 8192, NULL, 1, NULL, 0);
#endif

    Serial.println(F("All tasks created. Scheduler running.\n"));
    Serial.println(F("RTOS timing reports will appear every 5 seconds.\n"));
}

void loop()
{
    vTaskDelay(portMAX_DELAY);
}
