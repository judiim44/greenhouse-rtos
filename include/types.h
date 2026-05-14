#ifndef TYPES_H
#define TYPES_H

#include <Arduino.h>

typedef struct {
    int soilRaw;
    float tempC;
    float humidity;
    bool waterLow;
    bool dhtError;
    uint32_t timestampMs;
} SensorData_t;

#endif
