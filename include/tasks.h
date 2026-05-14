#ifndef TASKS_H
#define TASKS_H

void TaskReadSensors(void *pv);
void TaskProcess(void *pv);
void TaskUpdateLCD(void *pv);
void TaskFeedback(void *pv);
void TaskMonitor(void *pv);
void TaskMetrics(void *pv);     // RTOS timing reporter (prints every 5 s)

#ifndef WOKWI_SIM
void TaskTelegram(void *pv);    // Disabled in simulation (requires real WiFi)
#endif

void IRAM_ATTR floatSwitchISR();

#endif
