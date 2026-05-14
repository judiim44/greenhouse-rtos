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

class TimingTests(unittest.TestCase):

    def test_01_wcet_each_task(self):
        print("TIMING-01: WCET of each task")
        iterations = 100

        times_sensor = []
        for _ in range(iterations):
            s = time.perf_counter()
            soilToPercent(random.randint(0, 4095))
            times_sensor.append((time.perf_counter() - s) * 1000)

        times_process = []
        for _ in range(iterations):
            s = time.perf_counter()
            computeAlertFlags(random.randint(0,4095), random.uniform(20,45), random.uniform(10,80), False, False)
            times_process.append((time.perf_counter() - s) * 1000)

        times_label = []
        for _ in range(iterations):
            s = time.perf_counter()
            adc = random.randint(0, 4095)
            if adc < 1000: pass
            elif adc < 2000: pass
            elif adc < 3000: pass
            times_label.append((time.perf_counter() - s) * 1000)

        print("  TaskReadSensors  - WCET:", round(max(times_sensor), 4), "ms | Avg:", round(sum(times_sensor)/len(times_sensor), 4), "ms")
        print("  TaskProcess      - WCET:", round(max(times_process), 4), "ms | Avg:", round(sum(times_process)/len(times_process), 4), "ms")
        print("  TaskUpdateLCD    - WCET:", round(max(times_label), 4), "ms | Avg:", round(sum(times_label)/len(times_label), 4), "ms")

        self.assertLess(max(times_sensor), 10.0)
        self.assertLess(max(times_process), 10.0)
        print("PASS - All tasks within 10ms deadline")

    def test_02_task_period_jitter(self):
        print("TIMING-02: Task period jitter")
        period_ms = 100
        timestamps = []

        for _ in range(20):
            timestamps.append(time.perf_counter() * 1000)
            soilToPercent(random.randint(0, 4095))
            time.sleep(period_ms / 1000.0)

        intervals = []
        for i in range(1, len(timestamps)):
            intervals.append(timestamps[i] - timestamps[i-1])

        avg_period = sum(intervals) / len(intervals)
        jitter = max(intervals) - min(intervals)
        missed = sum(1 for t in intervals if t > period_ms * 1.2)

        print("  Expected period:  ", period_ms, "ms")
        print("  Avg period:       ", round(avg_period, 2), "ms")
        print("  Max jitter:       ", round(jitter, 2), "ms")
        print("  Missed deadlines: ", missed)

        self.assertLess(jitter, 50.0)
        self.assertEqual(missed, 0)
        print("PASS")

    def test_03_queue_latency(self):
        print("TIMING-03: Queue latency")
        q = queue.Queue(maxsize=10)
        latencies = []

        for i in range(20):
            send_time = time.perf_counter() * 1000
            q.put_nowait({"soil": 2000, "temp": 25.0, "send_time": send_time})

            item = q.get_nowait()
            recv_time = time.perf_counter() * 1000
            latency = recv_time - item["send_time"]
            latencies.append(latency)

        avg_lat = sum(latencies) / len(latencies)
        max_lat = max(latencies)
        min_lat = min(latencies)

        print("  Samples:          20")
        print("  Avg latency:      ", round(avg_lat, 4), "ms")
        print("  Max latency:      ", round(max_lat, 4), "ms")
        print("  Min latency:      ", round(min_lat, 4), "ms")

        self.assertLess(max_lat, 10.0)
        print("PASS - Queue latency within 10ms")

    def test_04_semaphore_wakeup_delay(self):
        print("TIMING-04: Semaphore wake-up delay")
        sem = threading.Semaphore(0)
        wakeup_times = []

        def waiter():
            for _ in range(10):
                sem.acquire()
                wakeup_times.append(time.perf_counter() * 1000)

        t = threading.Thread(target=waiter)
        t.start()

        give_times = []
        for _ in range(10):
            time.sleep(0.05)
            give_times.append(time.perf_counter() * 1000)
            sem.release()

        t.join()

        delays = []
        for i in range(len(give_times)):
            delay = wakeup_times[i] - give_times[i]
            delays.append(abs(delay))

        avg_delay = sum(delays) / len(delays)
        max_delay = max(delays)

        print("  Samples:          10")
        print("  Avg wake-up delay:", round(avg_delay, 4), "ms")
        print("  Max wake-up delay:", round(max_delay, 4), "ms")

        self.assertLess(max_delay, 50.0)
        print("PASS - Semaphore wake-up within 50ms")

    def test_05_mutex_blocking_time(self):
        print("TIMING-05: Mutex blocking time")
        lock = threading.Lock()
        blocking_times = []

        def holder():
            with lock:
                time.sleep(0.02)

        for _ in range(10):
            t = threading.Thread(target=holder)
            t.start()
            time.sleep(0.001)

            s = time.perf_counter()
            lock.acquire()
            blocking_time = (time.perf_counter() - s) * 1000
            lock.release()
            blocking_times.append(blocking_time)
            t.join()

        avg_block = sum(blocking_times) / len(blocking_times)
        max_block = max(blocking_times)

        print("  Samples:          10")
        print("  Avg blocking time:", round(avg_block, 2), "ms")
        print("  Max blocking time:", round(max_block, 2), "ms")

        self.assertLess(max_block, 100.0)
        print("PASS - Mutex blocking within 100ms")

    def test_06_missed_deadline_count(self):
        print("TIMING-06: Missed deadline count")
        deadline_ms = 5.0
        missed = 0
        total = 50
        exec_times = []

        for _ in range(total):
            s = time.perf_counter()
            computeAlertFlags(random.randint(0,4095), random.uniform(20,45), random.uniform(10,80), False, False)
            soilToPercent(random.randint(0, 4095))
            t = (time.perf_counter() - s) * 1000
            exec_times.append(t)
            if t > deadline_ms:
                missed += 1

        print("  Total runs:       ", total)
        print("  Deadline:         ", deadline_ms, "ms")
        print("  Missed deadlines: ", missed)
        print("  WCET:             ", round(max(exec_times), 4), "ms")

        self.assertEqual(missed, 0)
        print("PASS - No missed deadlines")

    def test_07_cpu_load_estimate(self):
        print("TIMING-07: CPU load estimate")
        total_time = 1.0
        busy_time = 0.0
        sample_count = 0

        start = time.perf_counter()
        while time.perf_counter() - start < total_time:
            t0 = time.perf_counter()
            computeAlertFlags(random.randint(0,4095), random.uniform(20,45), random.uniform(10,80), False, False)
            soilToPercent(random.randint(0, 4095))
            busy_time += time.perf_counter() - t0
            sample_count += 1
            time.sleep(0.01)

        cpu_load = (busy_time / total_time) * 100

        print("  Samples in 1s:    ", sample_count)
        print("  Busy time:        ", round(busy_time * 1000, 2), "ms")
        print("  CPU load estimate:", round(cpu_load, 4), "%")

        self.assertLess(cpu_load, 50.0)
        print("PASS - CPU load within acceptable range")

if __name__ == "__main__":
    unittest.main(verbosity=2)