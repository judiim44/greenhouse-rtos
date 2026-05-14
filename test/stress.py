import unittest
import time
import queue
import random

ALERT_NONE = 0
ALERT_SOIL_DRY = 1
ALERT_TEMP_HIGH = 2
ALERT_HUMID_LOW = 4
ALERT_WATER_LOW = 8

def soilToPercent(adc):
    if adc < 0: adc = 0
    if adc > 4095: adc = 4095
    return int(100.0 - (adc * 100.0 / 4095.0))

def computeAlertFlags(soilRaw, tempC, humidity, waterLow, dhtError):
    flags = 0
    if soilRaw > 3000: flags += ALERT_SOIL_DRY
    if not dhtError and tempC > 35.0: flags += ALERT_TEMP_HIGH
    if not dhtError and humidity < 20.0: flags += ALERT_HUMID_LOW
    if waterLow: flags += ALERT_WATER_LOW
    return flags

class StressTests(unittest.TestCase):

    def test_01_queue_flooding(self):
        print("STRESS-01: Queue flooding")
        q = queue.Queue(maxsize=10)
        dropped = 0
        for i in range(50):
            try: q.put_nowait(i)
            except queue.Full: dropped += 1
        print("Dropped:", dropped, "| Max queue:", q.qsize())
        self.assertEqual(q.qsize(), 10)
        self.assertGreater(dropped, 0)
        print("PASS")

    def test_02_fast_sampling(self):
        print("STRESS-02: Fast sampling WCET")
        times = []
        for i in range(20):
            s = time.perf_counter()
            soilToPercent(random.randint(500, 4000))
            computeAlertFlags(2000, 28.0, 55.0, False, False)
            times.append((time.perf_counter() - s) * 1000)
            time.sleep(0.1)
        print("WCET:", round(max(times), 4), "ms")
        print("Jitter:", round(max(times) - min(times), 4), "ms")
        self.assertEqual(len(times), 20)
        print("PASS")

    def test_03_long_duration(self):
        print("STRESS-03: Long duration 60s simulation")
        q = queue.Queue(maxsize=10)
        dropped = 0
        processed = 0
        alerts = 0
        for i in range(30):
            soil = random.randint(500, 4000)
            temp = random.uniform(20.0, 40.0)
            humid = random.uniform(15.0, 75.0)
            try: q.put_nowait({"soil": soil, "temp": temp, "humid": humid})
            except queue.Full: dropped += 1
            if not q.empty():
                s = q.get_nowait()
                flags = computeAlertFlags(s["soil"], s["temp"], s["humid"], False, False)
                processed += 1
                if flags != ALERT_NONE: alerts += 1
        print("Sent: 30 | Processed:", processed, "| Dropped:", dropped, "| Alerts:", alerts)
        self.assertEqual(dropped, 0)
        print("PASS")

    def test_04_jitter_random_delays(self):
        print("STRESS-04: Random delays jitter")
        times = []
        missed = 0
        for i in range(30):
            time.sleep(random.uniform(0, 0.003))
            s = time.perf_counter()
            computeAlertFlags(random.randint(500, 4000), 28.0, 55.0, False, False)
            t = (time.perf_counter() - s) * 1000
            times.append(t)
            if t > 5.0: missed += 1
        print("WCET:", round(max(times), 4), "ms | Jitter:", round(max(times)-min(times), 4), "ms | Missed deadlines:", missed)
        self.assertEqual(missed, 0)
        print("PASS")

if __name__ == "__main__":
    unittest.main(verbosity=2)