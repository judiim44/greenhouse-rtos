#include <Arduino.h>
#include <WiFi.h>
#include "telegram_handlers.h"
#include "shared_state.h"
#include "config.h"

String emojiForState(bool ok) { return ok ? "✅" : "⚠️"; }

String buildStatusMessage(const SensorData_t &snap, bool alert, uint8_t flags) {
    String m = "📊 *Greenhouse Status*\n";
    m += "━━━━━━━━━━━━━━━━\n";
    int soilPct = soilToPercent(snap.soilRaw);
    m += String(flags & ALERT_SOIL_DRY ? "⚠️" : "🌱") + " Soil:     `" + String(soilPct) + "%` (" + String(snap.soilRaw) + ")\n";

    if (snap.dhtError) {
        m += "❌ Temp:     `sensor error`\n";
        m += "❌ Humidity: `sensor error`\n";
    } else {
        m += String(flags & ALERT_TEMP_HIGH ? "🔥" : "🌡") + " Temp:     `" + String(snap.tempC, 1) + " °C`\n";
        m += String(flags & ALERT_HUMID_LOW ? "🏜" : "💧") + " Humidity: `" + String(snap.humidity, 0) + " %`\n";
    }
    m += String(snap.waterLow ? "🚱" : "🚰") + " Water:    `" + String(snap.waterLow ? "LOW" : "OK") + "`\n";
    m += "━━━━━━━━━━━━━━━━\n";
    m += emojiForState(!alert) + " *" + String(alert ? "Alert active" : "All good") + "*";
    return m;
}

String buildAlertMessage(const SensorData_t &snap, uint8_t flags) {
    String m = "🚨 *ALERT — Greenhouse needs attention*\n\n";
    if (flags & ALERT_SOIL_DRY) m += "🌱 Soil is too dry: `" + String(soilToPercent(snap.soilRaw)) + "%`\n";
    if (flags & ALERT_TEMP_HIGH) m += "🔥 Temperature high: `" + String(snap.tempC, 1) + " °C`\n";
    if (flags & ALERT_HUMID_LOW) m += "🏜 Humidity low: `" + String(snap.humidity, 0) + " %`\n";
    if (flags & ALERT_WATER_LOW) m += "🚱 Water reservoir low\n";
    m += "\nUse /status for full details.";
    return m;
}

String mainKeyboard() {
    return "[[\"/status\",\"/history\"],[\"/thresholds\",\"/stats\"],[\"/mute\",\"/help\"]]";
}

void handleTelegramCommands(UniversalTelegramBot &bot) {
    String text = bot.messages[0].text;
    String from = bot.messages[0].chat_id;
    String name = bot.messages[0].from_name;
    if (name.length() == 0) name = "friend";

    String cmd = text;
    cmd.toLowerCase();
    cmd.trim();

    if (cmd == "/start") {
        String m = "👋 Hello *" + name + "*!\n\nI'm your greenhouse controller. I'll watch your plants and ping you when something needs attention.\n\nTap a button below to begin, or send /help for the full menu.";
        bot.sendMessageWithReplyKeyboard(from, m, "Markdown", mainKeyboard(), true, false, false);
    } else if (cmd == "/help") {
        String m = "📖 *Command reference*\n\n*Monitoring*\n/status — current sensor readings\n/history — last 10 samples\n/stats — system diagnostics\n\n*Control*\n/water — manual buzzer test\n/mute — pause notifications\n/unmute — resume notifications\n\n*Settings*\n/thresholds — view current limits\n/setsoil 3200 — set soil-dry limit\n/settemp 32 — set max temp °C\n/sethumid 25 — set min humidity %";
        bot.sendMessage(from, m, "Markdown");
    } else if (cmd == "/status") {
        SensorData_t snap; bool alert; uint8_t flags;
        if (xSemaphoreTake(dataMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
            snap = g_shared; alert = g_alertActive; flags = g_alertFlags;
            xSemaphoreGive(dataMutex);
            bot.sendMessage(from, buildStatusMessage(snap, alert, flags), "Markdown");
        }
    } else if (cmd == "/history") {
        String m = "📜 *Last " + String(g_historyCount) + " readings*\n```\nTime   Soil  Temp  Hum\n";
        if (xSemaphoreTake(dataMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
            for (int i = 0; i < g_historyCount; i++) {
                int idx = (g_historyHead - g_historyCount + i + HISTORY_SIZE) % HISTORY_SIZE;
                SensorData_t &h = g_history[idx];
                char line[40];
                snprintf(line, sizeof(line), "%5lus %4d  %4.1f  %3.0f\n",
                         (unsigned long)((h.timestampMs - g_bootTimeMs) / 1000), h.soilRaw, h.tempC, h.humidity);
                m += line;
            }
            xSemaphoreGive(dataMutex);
        }
        m += "```";
        bot.sendMessage(from, m, "Markdown");
    } else if (cmd == "/stats") {
        String m = "🔧 *System Diagnostics*\n━━━━━━━━━━━━━━━━\n";
        m += "⏱ Uptime: `" + formatUptime(millis() - g_bootTimeMs) + "`\n";
        m += "💾 Free heap: `" + String(esp_get_free_heap_size()) + " B`\n";
        m += "📡 WiFi RSSI: `" + String(WiFi.RSSI()) + " dBm`\n";
        m += "📥 Dropped: `" + String(g_droppedSamples) + "`\n";
        m += "🚨 Alerts: `" + String(g_alertCount) + "`\n";
        m += "⚡ ISR fires: `" + String(g_isrCount) + "`\n";
        m += "🔕 Muted: `" + String(g_telegramMuted ? "yes" : "no") + "`";
        bot.sendMessage(from, m, "Markdown");
    } else if (cmd == "/thresholds") {
        String m = "🎚 *Current Thresholds*\n\n🌱 Soil dry above: `" + String(threshSoilDry) + "` (raw ADC)\n🔥 Temp high above: `" + String(threshTempHigh, 1) + " °C`\n🏜 Humidity low below: `" + String(threshHumidLow, 0) + " %`\n\n_Change with /setsoil N, /settemp N, /sethumid N_";
        bot.sendMessage(from, m, "Markdown");
    } else if (cmd.startsWith("/setsoil")) {
        int val = text.substring(8).toInt();
        if (val > 0 && val < 4096) { threshSoilDry = val; bot.sendMessage(from, "✅ Soil-dry threshold set to *" + String(val) + "*", "Markdown"); }
        else bot.sendMessage(from, "❌ Usage: `/setsoil N` where 1 ≤ N ≤ 4095", "Markdown");
    } else if (cmd.startsWith("/settemp")) {
        float val = text.substring(8).toFloat();
        if (val > 0 && val < 60) { threshTempHigh = val; bot.sendMessage(from, "✅ Temp-high threshold set to *" + String(val, 1) + " °C*", "Markdown"); }
        else bot.sendMessage(from, "❌ Usage: `/settemp N` where 1 ≤ N ≤ 59", "Markdown");
    } else if (cmd.startsWith("/sethumid")) {
        float val = text.substring(9).toFloat();
        if (val > 0 && val < 100) { threshHumidLow = val; bot.sendMessage(from, "✅ Humidity-low threshold set to *" + String(val, 0) + " %*", "Markdown"); }
        else bot.sendMessage(from, "❌ Usage: `/sethumid N` where 1 ≤ N ≤ 99", "Markdown");
    } else if (cmd == "/water") {
        xSemaphoreGive(alertSemaphore);
        bot.sendMessage(from, "💧 Manual buzzer/LED test triggered.", "Markdown");
    } else if (cmd == "/mute") {
        g_telegramMuted = true;
        bot.sendMessage(from, "🔕 Notifications muted. Send /unmute to re-enable.", "Markdown");
    } else if (cmd == "/unmute") {
        g_telegramMuted = false;
        bot.sendMessage(from, "🔔 Notifications resumed.", "Markdown");
    } else {
        String suggestion = "";
        if (cmd.indexOf("stat") >= 0) suggestion = "/status";
        else if (cmd.indexOf("hist") >= 0) suggestion = "/history";
        else if (cmd.indexOf("temp") >= 0) suggestion = "/settemp";
        else if (cmd.indexOf("soil") >= 0) suggestion = "/setsoil";
        else if (cmd.indexOf("hum") >= 0) suggestion = "/sethumid";
        else if (cmd.indexOf("mute") >= 0) suggestion = "/mute";
        else if (cmd.indexOf("help") >= 0) suggestion = "/help";

        String m = "🤔 I didn't recognize `" + text + "`";
        if (suggestion.length() > 0) m += "\n\nDid you mean *" + suggestion + "*?";
        else m += "\n\nTry /help to see all commands.";
        bot.sendMessage(from, m, "Markdown");
    }
}
