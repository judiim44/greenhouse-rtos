# Smart Greenhouse Controller - System Architecture

This document describes the internal workings, data flow, and task architecture of the Greenhouse Monitoring System.

## 1. Project Overview
The system is built on an **ESP32** using the **Arduino Framework** and **FreeRTOS**. It monitors soil moisture, temperature, and humidity, and features a high-reliability float switch interrupt for water level detection.

## 2. Modular File Structure
The code is split into logical modules to improve maintainability:

*   `include/config.h`: Centralized hardware pin definitions and network credentials.
*   `include/shared_state.h`: Global variables, semaphores, and queue handles.
*   `src/main.cpp`: The entry point that initializes hardware and schedules RTOS tasks.
*   `src/tasks/`: Contains the implementation of individual system behaviors (Sensors, OLED, Telegram, etc.).

## 3. Data Flow Diagram

```mermaid
graph TD
    %% Hardware Inputs
    subgraph Hardware
        S1[DHT22 Sensor] -->|Digital| T1
        S2[Soil Potentiometer] -->|Analog| T1
        S3[Float Switch Button] -->|GPIO Interrupt| ISR
    end

    %% Task Layer
    subgraph FreeRTOS Tasks
        ISR[floatSwitchISR] -->|Latch Flag| T1[TaskReadSensors]
        T1 -->|SensorData_t Packet| Q[sensorQueue]
        Q --> T2[TaskProcess]
        
        T2 -->|Mutex Protected Data| SG[g_shared State]
        T2 -->|Alert Detected| Sem[alertSemaphore]
        
        SG --> T3[TaskUpdateLCD]
        SG --> T4[TaskTelegram]
        Sem --> T5[TaskFeedback]
    end

    %% Outputs
    subgraph Outputs
        T3 -->|I2C| OLED[SSD1306 Display]
        T4 -->|HTTPS| BOT[Telegram Bot]
        T5 -->|PWM/GPIO| BZ[Buzzer & LED]
    end
```

## 4. Task Breakdown

| Task Name | Priority | Core | Responsibility |
| :--- | :---: | :---: | :--- |
| **TaskReadSensors** | 1 | 1 | Reads DHT22, Soil ADC, and Float Switch latch every 2 seconds. |
| **TaskProcess** | 2 | 1 | Processes raw data, checks thresholds, and updates global history. |
| **TaskUpdateLCD** | 1 | 1 | Refreshes the 128x64 OLED display every 500ms. |
| **TaskFeedback** | 3 | 1 | High-priority task that triggers the buzzer and LED on alert "rising edges". |
| **TaskTelegram** | 1 | 0 | Handles WiFi connection and Telegram Bot HTTPS polling. |
| **TaskMonitor** | 1 | 0 | Low-priority diagnostic task (Heap, Uptime, ISR counts). |

## 5. Key Logic Features

### Float Switch Latching
To ensure no water-low event is missed between sensor polling cycles:
1.  **Hardware Interrupt:** The button on GPIO32 triggers `floatSwitchISR` immediately on a `FALLING` edge.
2.  **Latch Flag:** The ISR sets a `g_waterLowLatched` boolean to `true`.
3.  **Consumption:** `TaskReadSensors` reads this flag, incorporates it into the data packet, and resets it to `false`.

### Threshold Management
Thresholds (Soil, Temp, Humidity) are marked `volatile` and protected by `dataMutex`. They can be viewed and modified in real-time via Telegram commands (`/thresholds`, `/settemp`, etc.).

### Feedback Synchronization
The **alertSemaphore** ensures that the buzzer only beeps once when a *new* alert condition is met. This synchronization prevents redundant beeping while ensuring the OLED and Telegram updates appear simultaneously with the sound.

---
*Created on May 12, 2026*
