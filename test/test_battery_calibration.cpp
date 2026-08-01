/**
 * test_battery_calibration.cpp
 *
 * Unit tests for the Controller Battery::mapRawReading() polynomial calibration.
 * Inlines the polynomial function for both MissionCtrl and Basic variants.
 *
 * The polynomial: voltage = FACTOR2 * raw^2 + FACTOR1 * raw + FACTOR0
 * produces millivolt values from ADC readings.
 *
 * Requirements covered: 21.1, 21.2
 *
 * Compile:
 *   g++ -std=c++17 -I../../Perse-Common/test -o test_battery_calibration test_battery_calibration.cpp && ./test_battery_calibration
 */

#include "freertos_mock.h"
#include <cmath>
#include <cstdint>
#include <cstdio>

// =============================================================================
// Inlined mapRawReading polynomial for MissionCtrl variant
// From: Perse_Controller-Firmware/main/src/Devices/Battery.cpp
//
// #define FACTOR2 (-0.000215947f)
// #define FACTOR1 2.4594f
// #define FACTOR0 (-1742.26f)
// #define MIN_READ 3600
// #define MAX_READ 4600
// =============================================================================

static constexpr float MC_FACTOR2 = -0.000215947f;
static constexpr float MC_FACTOR1 = 2.4594f;
static constexpr float MC_FACTOR0 = -1742.26f;
static constexpr uint16_t MC_MIN_READ = 3600;
static constexpr uint16_t MC_MAX_READ = 4600;

static uint16_t mapRawReading_MissionCtrl(uint16_t reading) {
    const float fval = reading;
    return static_cast<uint16_t>(std::round(MC_FACTOR0 + fval * MC_FACTOR1 + std::pow(fval, 2.0f) * MC_FACTOR2));
}

// =============================================================================
// Inlined mapRawReading polynomial for Basic variant
// From: Perse_Controller-Firmware/main/src/Devices/Battery.cpp
//
// #define FACTOR2 (-0.000163675f)
// #define FACTOR1 2.13009f
// #define FACTOR0 (-1678.34f)
// #define MIN_READ 3600
// #define MAX_READ 4200
// =============================================================================

static constexpr float BASIC_FACTOR2 = -0.000163675f;
static constexpr float BASIC_FACTOR1 = 2.13009f;
static constexpr float BASIC_FACTOR0 = -1678.34f;
static constexpr uint16_t BASIC_MIN_READ = 3600;
static constexpr uint16_t BASIC_MAX_READ = 4200;

static uint16_t mapRawReading_Basic(uint16_t reading) {
    const float fval = reading;
    return static_cast<uint16_t>(std::round(BASIC_FACTOR0 + fval * BASIC_FACTOR1 + std::pow(fval, 2.0f) * BASIC_FACTOR2));
}

// =============================================================================
// Helper: Check voltage is within ±10mV of expected
// =============================================================================

static bool withinTolerance(uint16_t actual, uint16_t expected, uint16_t tolerance = 10) {
    int diff = static_cast<int>(actual) - static_cast<int>(expected);
    return std::abs(diff) <= static_cast<int>(tolerance);
}

// =============================================================================
// Hand-calculated expected voltages (using double precision for reference):
//
// MissionCtrl at ADC=3600:
//   -0.000215947 * 3600^2 + 2.4594 * 3600 - 1742.26
//   = -0.000215947 * 12960000 + 8853.84 - 1742.26
//   = -2798.67 + 8853.84 - 1742.26
//   ≈ 4312.91 → rounds to 4313 mV
//
// MissionCtrl at ADC=4600:
//   -0.000215947 * 4600^2 + 2.4594 * 4600 - 1742.26
//   = -0.000215947 * 21160000 + 11313.24 - 1742.26
//   = -4569.24 + 11313.24 - 1742.26
//   ≈ 5001.74 → rounds to 5002 mV
//
// Basic at ADC=3600:
//   -0.000163675 * 3600^2 + 2.13009 * 3600 - 1678.34
//   = -0.000163675 * 12960000 + 7668.324 - 1678.34
//   = -2121.23 + 7668.324 - 1678.34
//   ≈ 3868.75 → rounds to 3869 mV
//
// Basic at ADC=4200:
//   -0.000163675 * 4200^2 + 2.13009 * 4200 - 1678.34
//   = -0.000163675 * 17640000 + 8946.378 - 1678.34
//   = -2887.24 + 8946.378 - 1678.34
//   ≈ 4380.80 → rounds to 4381 mV
// =============================================================================

// We compute reference values with double precision for accurate expected values
static uint16_t referenceCalc(double factor2, double factor1, double factor0, double reading) {
    double voltage = factor2 * reading * reading + factor1 * reading + factor0;
    return static_cast<uint16_t>(std::round(voltage));
}

// =============================================================================
// Tests
// =============================================================================

/**
 * Requirement 21.1: MissionCtrl variant produces voltage within ±10mV at MIN_READ (3600)
 */
void test_missionctrl_min_read() {
    uint16_t actual = mapRawReading_MissionCtrl(MC_MIN_READ);
    uint16_t expected = referenceCalc(-0.000215947, 2.4594, -1742.26, 3600.0);

    printf("    MissionCtrl at ADC=%u: actual=%u mV, expected=%u mV",
           MC_MIN_READ, actual, expected);

    ASSERT(withinTolerance(actual, expected, 10));
}

/**
 * Requirement 21.1: MissionCtrl variant produces voltage within ±10mV at MAX_READ (4600)
 */
void test_missionctrl_max_read() {
    uint16_t actual = mapRawReading_MissionCtrl(MC_MAX_READ);
    uint16_t expected = referenceCalc(-0.000215947, 2.4594, -1742.26, 4600.0);

    printf("    MissionCtrl at ADC=%u: actual=%u mV, expected=%u mV",
           MC_MAX_READ, actual, expected);

    ASSERT(withinTolerance(actual, expected, 10));
}

/**
 * Requirement 21.2: Basic variant produces voltage within ±10mV at MIN_READ (3600)
 */
void test_basic_min_read() {
    uint16_t actual = mapRawReading_Basic(BASIC_MIN_READ);
    uint16_t expected = referenceCalc(-0.000163675, 2.13009, -1678.34, 3600.0);

    printf("    Basic at ADC=%u: actual=%u mV, expected=%u mV",
           BASIC_MIN_READ, actual, expected);

    ASSERT(withinTolerance(actual, expected, 10));
}

/**
 * Requirement 21.2: Basic variant produces voltage within ±10mV at MAX_READ (4200)
 */
void test_basic_max_read() {
    uint16_t actual = mapRawReading_Basic(BASIC_MAX_READ);
    uint16_t expected = referenceCalc(-0.000163675, 2.13009, -1678.34, 4200.0);

    printf("    Basic at ADC=%u: actual=%u mV, expected=%u mV",
           BASIC_MAX_READ, actual, expected);

    ASSERT(withinTolerance(actual, expected, 10));
}

// =============================================================================
// Main
// =============================================================================

int main() {
    printf("=== Battery Calibration Polynomial Tests ===\n");

    RUN_TEST(test_missionctrl_min_read);
    RUN_TEST(test_missionctrl_max_read);
    RUN_TEST(test_basic_min_read);
    RUN_TEST(test_basic_max_read);

    TEST_SUMMARY();
}
