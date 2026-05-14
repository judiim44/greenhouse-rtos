#include "shared_state.h"
#include "config.h"
#include "secrets.h"

// Initialize Global State
SensorData_t g_shared = {0, 0.0f, 0.0f, false, false, 0};
volatile bool g_alertActive = false;
volatile uint8_t g_alertFlags = 0;
volatile bool g_telegramMuted = false;

volatile int threshSoilDry = 3000;
volatile float threshTempHigh = 35.0f;
volatile float threshHumidLow = 20.0f;

SensorData_t g_history[HISTORY_SIZE];
volatile uint8_t g_historyHead = 0;
volatile uint8_t g_historyCount = 0;

volatile uint32_t g_droppedSamples = 0;
volatile uint32_t g_isrCount = 0;
volatile uint32_t g_alertCount = 0;
uint32_t g_bootTimeMs = 0;
volatile bool g_waterLowLatched = false;

QueueHandle_t sensorQueue = NULL;
SemaphoreHandle_t dataMutex = NULL;
SemaphoreHandle_t alertSemaphore = NULL;
SemaphoreHandle_t serialMutex = NULL;

const char* ssid = SECRET_SSID;
const char* password = SECRET_PASS;
const char* botToken = SECRET_BOT_TOKEN;
const long chatId = SECRET_CHAT_ID;

// Helper Implementations
void safePrint(const String &msg) {
    if (xSemaphoreTake(serialMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        Serial.println(msg);
        xSemaphoreGive(serialMutex);
    }
}

const char *soilLabel(int raw) {
    if (raw < 1000) return "Very Wet";
    if (raw < 2000) return "Wet     ";
    if (raw < 3000) return "Dry     ";
    return "Very Dry";
}

int soilToPercent(int adc) {
    if (adc < 0) adc = 0;
    if (adc > 4095) adc = 4095;
    return (int)(100.0f - (adc * 100.0f / 4095.0f));
}

uint8_t computeAlertFlags(const SensorData_t &s) {
    uint8_t flags = 0;
    if (s.soilRaw > threshSoilDry) flags |= ALERT_SOIL_DRY;
    if (!s.dhtError && s.tempC > threshTempHigh) flags |= ALERT_TEMP_HIGH;
    if (!s.dhtError && s.humidity < threshHumidLow) flags |= ALERT_HUMID_LOW;
    if (s.waterLow) flags |= ALERT_WATER_LOW;
    return flags;
}

String formatUptime(uint32_t ms) {
    uint32_t sec = ms / 1000;
    uint32_t h = sec / 3600;
    uint32_t m = (sec % 3600) / 60;
    uint32_t s = sec % 60;
    char buf[20];
    snprintf(buf, sizeof(buf), "%luh %lum %lus",
             (unsigned long)h, (unsigned long)m, (unsigned long)s);
    return String(buf);
}
