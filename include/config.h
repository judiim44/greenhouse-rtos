#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// ============================================================
//  PIN DEFINITIONS
// ============================================================
#define SOIL_PIN 34
#define FLOAT_SW_PIN 32
#define BUZZER_PIN 26
#define STATUS_LED 27
#define DHT_PIN 4

// ============================================================
//  DISPLAY SETTINGS
// ============================================================
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64

// ============================================================
//  DHT SETTINGS
// ============================================================
#define DHT_TYPE DHT22

// ============================================================
//  TELEGRAM SETTINGS
// ============================================================
extern const char* ssid;
extern const char* password;
extern const char* botToken;
extern const long chatId;

// ============================================================
//  ALERT BIT FLAGS
// ============================================================
#define ALERT_NONE 0
#define ALERT_SOIL_DRY (1 << 0)
#define ALERT_TEMP_HIGH (1 << 1)
#define ALERT_HUMID_LOW (1 << 2)
#define ALERT_WATER_LOW (1 << 3)

#endif
