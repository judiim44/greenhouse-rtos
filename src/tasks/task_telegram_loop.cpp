#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <UniversalTelegramBot.h>
#include "shared_state.h"
#include "config.h"
#include "telegram_handlers.h"

WiFiClientSecure tgClient;
UniversalTelegramBot bot(botToken, tgClient);

void TaskTelegram(void *pv) {
    WiFi.begin(ssid, password);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    tgClient.setInsecure();

    safePrint("[Telegram] connecting to WiFi...");
    uint32_t startConnect = millis();
    while (WiFi.status() != WL_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(500));
        if (millis() - startConnect > 30000) {
            safePrint("[Telegram] WiFi timeout, retrying in background");
            break;
        }
    }

    if (WiFi.status() == WL_CONNECTED) {
        safePrint("[Telegram] WiFi connected: " + WiFi.localIP().toString());
        vTaskDelay(pdMS_TO_TICKS(1000));
        String greeting = "🌱 *Greenhouse Online*\n━━━━━━━━━━━━━━━━\n📡 IP: `" + WiFi.localIP().toString() + "`\n📶 Signal: `" + String(WiFi.RSSI()) + " dBm`\n⏱ Boot OK\n\nSend /help to see what I can do, or tap a button below.";
        bot.sendMessageWithReplyKeyboard(String(chatId), greeting, "Markdown", mainKeyboard(), true, false, false);
    }

    uint32_t lastAlertNotified = 0;
    bool lastAlertState = false;

    for (;;) {
        if (WiFi.status() != WL_CONNECTED) {
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        bool alert; uint8_t flags; SensorData_t snap;
        if (xSemaphoreTake(dataMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            alert = g_alertActive; flags = g_alertFlags; snap = g_shared;
            xSemaphoreGive(dataMutex);

            if (!g_telegramMuted) {
                if (alert && !lastAlertState) {
                    bot.sendMessage(String(chatId), buildAlertMessage(snap, flags), "Markdown");
                    lastAlertNotified = millis();
                } else if (alert && (millis() - lastAlertNotified > 300000)) {
                    bot.sendMessage(String(chatId), "⏰ *Reminder:* greenhouse still in alert state.\n\n" + buildAlertMessage(snap, flags), "Markdown");
                    lastAlertNotified = millis();
                } else if (!alert && lastAlertState) {
                    bot.sendMessage(String(chatId), "✅ *All clear* — conditions back to normal.", "Markdown");
                }
            }
            lastAlertState = alert;
        }

        int n = bot.getUpdates(bot.last_message_received + 1);
        while (n) {
            handleTelegramCommands(bot);
            n = bot.getUpdates(bot.last_message_received + 1);
        }
        vTaskDelay(pdMS_TO_TICKS(1500));
    }
}
