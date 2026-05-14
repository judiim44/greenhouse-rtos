import unittest

def soilToPercent(adc):
    if adc < 0:
        adc = 0
    if adc > 4095:
        adc = 4095
    return int(100.0 - (adc * 100.0 / 4095.0))

def soilLabel(raw):
    if raw < 1000:
        return "Very Wet"
    if raw < 2000:
        return "Wet"
    if raw < 3000:
        return "Dry"
    return "Very Dry"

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
    if soilRaw > threshSoilDry:
        flags |= ALERT_SOIL_DRY
    if not dhtError and tempC > threshTempHigh:
        flags |= ALERT_TEMP_HIGH
    if not dhtError and humidity < threshHumidLow:
        flags |= ALERT_HUMID_LOW
    if waterLow:
        flags |= ALERT_WATER_LOW
    return flags

class TestSoilToPercent(unittest.TestCase):
    def test_ST01(self):
        result = soilToPercent(2047)
        self.assertAlmostEqual(result, 50, delta=2)
        print("  ST-01 PASS: ADC=2047 ->", result, "%")
    def test_ST02(self):
        result = soilToPercent(4095)
        self.assertEqual(result, 0)
        print("  ST-02 PASS: ADC=4095 ->", result, "%")
    def test_ST03(self):
        result = soilToPercent(0)
        self.assertEqual(result, 100)
        print("  ST-03 PASS: ADC=0 ->", result, "%")
    def test_ST04(self):
        result = soilToPercent(-100)
        self.assertEqual(result, 100)
        print("  ST-04 PASS: ADC=-100 ->", result, "% (clamped)")
    def test_ST05(self):
        result = soilToPercent(9999)
        self.assertEqual(result, 0)
        print("  ST-05 PASS: ADC=9999 ->", result, "% (clamped)")

class TestSoilLabel(unittest.TestCase):
    def test_ST06(self):
        result = soilLabel(500)
        self.assertEqual(result, "Very Wet")
        print("  ST-06 PASS: ADC=500 ->", result)
    def test_ST07(self):
        result = soilLabel(1500)
        self.assertEqual(result, "Wet")
        print("  ST-07 PASS: ADC=1500 ->", result)
    def test_ST08(self):
        result = soilLabel(2500)
        self.assertEqual(result, "Dry")
        print("  ST-08 PASS: ADC=2500 ->", result)
    def test_ST09(self):
        result = soilLabel(3500)
        self.assertEqual(result, "Very Dry")
        print("  ST-09 PASS: ADC=3500 ->", result)
    def test_ST10(self):
        result = soilLabel(1000)
        self.assertEqual(result, "Wet")
        print("  ST-10 PASS: ADC=1000 ->", result)

class TestComputeAlertFlags(unittest.TestCase):
    def test_ST11(self):
        flags = computeAlertFlags(2000, 25.0, 60.0, False, False)
        self.assertEqual(flags, ALERT_NONE)
        print("  ST-11 PASS: Normal -> flags=0x00")
    def test_ST12(self):
        flags = computeAlertFlags(3500, 25.0, 60.0, False, False)
        self.assertTrue(flags & ALERT_SOIL_DRY)
        print("  ST-12 PASS: Soil dry -> flags=0x01")
    def test_ST13(self):
        flags = computeAlertFlags(2000, 38.0, 60.0, False, False)
        self.assertTrue(flags & ALERT_TEMP_HIGH)
        print("  ST-13 PASS: High temp -> flags=0x02")
    def test_ST14(self):
        flags = computeAlertFlags(2000, 25.0, 10.0, False, False)
        self.assertTrue(flags & ALERT_HUMID_LOW)
        print("  ST-14 PASS: Low humidity -> flags=0x04")
    def test_ST15(self):
        flags = computeAlertFlags(2000, 25.0, 60.0, True, False)
        self.assertTrue(flags & ALERT_WATER_LOW)
        print("  ST-15 PASS: Water low -> flags=0x08")
    def test_ST16(self):
        flags = computeAlertFlags(3500, 40.0, 10.0, True, False)
        self.assertTrue(flags & ALERT_SOIL_DRY)
        self.assertTrue(flags & ALERT_TEMP_HIGH)
        self.assertTrue(flags & ALERT_HUMID_LOW)
        self.assertTrue(flags & ALERT_WATER_LOW)
        print("  ST-16 PASS: All alerts -> flags=0x0F")
    def test_ST17(self):
        flags = computeAlertFlags(2000, 99.0, 0.0, False, True)
        self.assertFalse(flags & ALERT_TEMP_HIGH)
        self.assertFalse(flags & ALERT_HUMID_LOW)
        print("  ST-17 PASS: DHT error -> alerts ignored, flags=0x00")
    def test_ST18(self):
        flags = computeAlertFlags(3000, 25.0, 60.0, False, False)
        self.assertFalse(flags & ALERT_SOIL_DRY)
        print("  ST-18 PASS: Soil=3000 exact -> no alert")
    def test_ST19(self):
        flags = computeAlertFlags(3001, 25.0, 60.0, False, False)
        self.assertTrue(flags & ALERT_SOIL_DRY)
        print("  ST-19 PASS: Soil=3001 -> ALERT")
    def test_ST20(self):
        flags = computeAlertFlags(2000, 35.0, 60.0, False, False)
        self.assertFalse(flags & ALERT_TEMP_HIGH)
        print("  ST-20 PASS: Temp=35.0 exact -> no alert")

if __name__ == "__main__":
    print("=" * 60)
    print("  GREENHOUSE CONTROLLER - SOFTWARE SYSTEM TESTS")
    print("=" * 60)
    loader = unittest.TestLoader()
    suite = unittest.TestSuite()
    suite.addTests(loader.loadTestsFromTestCase(TestSoilToPercent))
    suite.addTests(loader.loadTestsFromTestCase(TestSoilLabel))
    suite.addTests(loader.loadTestsFromTestCase(TestComputeAlertFlags))
    runner = unittest.TextTestRunner(verbosity=0)
    result = runner.run(suite)
    print("\n" + "=" * 60)
    total = result.testsRun
    passed = total - len(result.failures) - len(result.errors)
    print("  RESULTS:", passed, "/", total, "PASSED")
    if result.wasSuccessful():
        print("  STATUS: ALL TESTS PASSED")
    else:
        print("  STATUS: SOME TESTS FAILED")
    print("=" * 60)