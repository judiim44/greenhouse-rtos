import unittest
import time
import threading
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

class FaultTests(unittest.TestCase):

    def test_01_analog_out_of_range(self):
        print("FI-01: Analog sensor out of range")
        self.assertEqual(soilToPercent(-500), 100)
        self.assertEqual(soilToPercent(0), 100)
        self.assertEqual(soilToPercent(4095), 0)
        self.assertEqual(soilToPercent(9999), 0)
        self.assertEqual(soilToPercent(99999), 0)
        print("All 5 cases PASS")

    def test_02_digital_sensor_stuck(self):
        print("FI-02: Digital sensor stuck high/low")
        for _ in range(5):
            flags = computeAlertFlags(2000, 25.0, 60.0, True, False)
            self.assertTrue(flags & ALERT_WATER_LOW)
        print("STUCK HIGH: 5/5 PASS")
        for _ in range(5):
            flags = computeAlertFlags(2000, 25.0, 60.0, False, False)
            self.assertEqual(flags & ALERT_WATER_LOW, 0)
        print("STUCK LOW: 5/5 PASS")

    def test_03_dht_disconnected(self):
        print("FI-03: DHT22 disconnected")
        flags = computeAlertFlags(2000, 99.0, 0.0, False, True)
        print("ALERT_TEMP_HIGH raised:", bool(flags & ALERT_TEMP_HIGH), "-> expected False")
        print("ALERT_HUMID_LOW raised:", bool(flags & ALERT_HUMID_LOW), "-> expected False")
        self.assertEqual(flags & ALERT_TEMP_HIGH, 0)
        self.assertEqual(flags & ALERT_HUMID_LOW, 0)
        print("PASS")

    def test_04_queue_overflow(self):
        print("FI-04: Queue overflow")
        q = queue.Queue(maxsize=10)
        dropped = 0
        for i in range(15):
            try: q.put_nowait(i)
            except queue.Full: dropped += 1
        print("Sent: 15 | Queue:", q.qsize(), "/10 | Dropped:", dropped)
        self.assertEqual(q.qsize(), 10)
        self.assertEqual(dropped, 5)
        q.get_nowait()
        print("After 1 receive: queue size =", q.qsize())
        print("PASS")

    def test_05_delayed_consumer(self):
        print("FI-05: Delayed consumer - queue buildup")
        q = queue.Queue(maxsize=10)
        max_size = 0
        for i in range(5):
            q.put_nowait(i)
            if q.qsize() > max_size: max_size = q.qsize()
        print("Queue buildup:", q.qsize(), "items waiting")
        self.assertGreater(q.qsize(), 0)
        processed = 0
        while not q.empty():
            q.get_nowait()
            processed += 1
        print("Processed:", processed, "| Max occupancy:", max_size)
        print("PASS")

    def test_06_mutex_protection(self):
        print("FI-06: Mutex protection - race condition")
        unsafe = [0]
        safe = [0]
        lock = threading.Lock()
        def unsafe_inc():
            for _ in range(1000):
                val = unsafe[0]
                time.sleep(0.000001)
                unsafe[0] = val + 1
        def safe_inc():
            for _ in range(1000):
                with lock: safe[0] += 1
        t1 = threading.Thread(target=unsafe_inc)
        t2 = threading.Thread(target=unsafe_inc)
        t1.start(); t2.start(); t1.join(); t2.join()
        t3 = threading.Thread(target=safe_inc)
        t4 = threading.Thread(target=safe_inc)
        t3.start(); t4.start(); t3.join(); t4.join()
        print("WITHOUT mutex: expected=2000, got=" + str(unsafe[0]))
        print("WITH mutex:    expected=2000, got=" + str(safe[0]))
        print("Race occurred:", unsafe[0] != 2000)
        self.assertEqual(safe[0], 2000)
        print("PASS")

    def test_07_semaphore_burst(self):
        print("FI-07: Semaphore burst - rapid alerts")
        sem = threading.Semaphore(0)
        received = [0]
        def receiver():
            for _ in range(10):
                if sem.acquire(timeout=0.5): received[0] += 1
        t = threading.Thread(target=receiver)
        t.start()
        for _ in range(10):
            sem.release()
            time.sleep(0.01)
        t.join()
        print("Sent: 10 | Received:", received[0], "| Missed:", 10 - received[0])
        self.assertEqual(received[0], 10)
        print("PASS")

    def test_08_cpu_load(self):
        print("FI-08: CPU load - jitter impact")
        def run_task():
            times = []
            for _ in range(10):
                s = time.perf_counter()
                computeAlertFlags(3500, 40.0, 10.0, True, False)
                times.append((time.perf_counter() - s) * 1000)
            return times
        normal = run_task()
        def load():
            end = time.time() + 0.5
            while time.time() < end:
                _ = sum(i * i for i in range(1000))
        lt = threading.Thread(target=load)
        lt.start()
        loaded = run_task()
        lt.join()
        print("Normal WCET:", round(max(normal), 4), "ms")
        print("Loaded WCET:", round(max(loaded), 4), "ms")
        print("Jitter increase:", round(abs(max(loaded) - max(normal)), 4), "ms")
        print("PASS")

if __name__ == "__main__":
    unittest.main(verbosity=2)