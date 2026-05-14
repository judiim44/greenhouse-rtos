import unittest
import time
import threading
import queue

def soilToPercent(adc):
    if adc < 0: adc = 0
    if adc > 4095: adc = 4095
    return int(100.0 - (adc * 100.0 / 4095.0))

ALERT_NONE      = 0
ALERT_SOIL_DRY  = (1 << 0)
ALERT_TEMP_HIGH = (1 << 1)
ALERT_HUMID_LOW = (1 << 2)
ALERT_WATER_LOW = (1 << 3)

threshSoilDry  = 3000
threshTempHigh = 35.0
threshHumidLow = 20.0

def computeAlertFlags(soilRaw, tempC, humidity, waterLow, dhtError):
    flags = 0
    if soilRaw > threshSoilDry: flags |= ALERT_SOIL_DRY
    if not dhtError and tempC > threshTempHigh: flags |= ALERT_TEMP_HIGH
    if not dhtError and humidity < threshHumidLow: flags |= ALERT_HUMID_LOW
    if waterLow: flags |= ALERT_WATER_LOW
    return flags

class QueueSimulator:
    def __init__(self):
        self.q = queue.Queue(maxsize=10)
        self.dropped_samples = 0
        self.max_queue_size = 0
    def send(self, soil, temp, humid, water_low, dht_error):
        sample = {"soilRaw": soil, "tempC": temp, "humidity": humid, "waterLow": water_low, "dhtError": dht_error}
        try:
            self.q.put_nowait(sample)
            size = self.q.qsize()
            if size > self.max_queue_size: self.max_queue_size = size
        except queue.Full:
            self.dropped_samples += 1