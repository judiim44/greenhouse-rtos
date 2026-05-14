#ifndef SECRETS_H
#define SECRETS_H

// Wokwi simulated WiFi (no real internet — Telegram task is disabled at
// compile-time when WOKWI_SIM=1 is set in platformio.ini build_flags)
#define SECRET_SSID      "Wokwi-GUEST"
#define SECRET_PASS      ""
#define SECRET_BOT_TOKEN "SIMULATION_NO_TOKEN"
#define SECRET_CHAT_ID   0L

#endif
