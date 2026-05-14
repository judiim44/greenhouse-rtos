#ifndef TELEGRAM_HANDLERS_H
#define TELEGRAM_HANDLERS_H

#include <ArduinoJson.h>
#include <UniversalTelegramBot.h>
#include "types.h"

void handleTelegramCommands(UniversalTelegramBot &bot);
String buildStatusMessage(const SensorData_t &snap, bool alert, uint8_t flags);
String buildAlertMessage(const SensorData_t &snap, uint8_t flags);
String mainKeyboard();

#endif
