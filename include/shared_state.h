#ifndef SHARED_STATE_H
#define SHARED_STATE_H

#include <Arduino.h>
#include "types.h"

// RTOS Primitives
extern QueueHandle_t sensorQueue;
extern SemaphoreHandle_t dataMutex;
extern SemaphoreHandle_t alertSemaphore;
extern SemaphoreHandle_t serialMutex;

// Global Shared State
extern SensorData_t g_shared;
extern volatile bool g_alertActive;
extern volatile uint8_t g_alertFlags;
extern volatile bool g_telegramMuted;

// Thresholds
extern volatile int threshSoilDry;
extern volatile float threshTempHigh;
extern volatile float threshHumidLow;

// History
#define HISTORY_SIZE 10
extern SensorData_t g_history[HISTORY_SIZE];
extern volatile uint8_t g_historyHead;
extern volatile uint8_t g_historyCount;

// Diagnostics
extern volatile uint32_t g_droppedSamples;
extern volatile uint32_t g_isrCount;
extern volatile uint32_t g_alertCount;
extern uint32_t g_bootTimeMs;
extern volatile bool g_waterLowLatched;

// Global Function Prototypes
void safePrint(const String &msg);
const char *soilLabel(int raw);
int soilToPercent(int adc);
uint8_t computeAlertFlags(const SensorData_t &s);
String formatUptime(uint32_t ms);

#endif
