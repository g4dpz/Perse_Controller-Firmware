#include <unity.h>
#include "Util/Hysteresis.h"

// Test fixture: thresholds {0, 100, 200, 300} with margin 5
// Levels: 0 (0-100), 1 (100-200), 2 (200-300)

void setUp(void) {}
void tearDown(void) {}

// --- Level stability tests ---

void test_level_stable_within_range(void) {
    Hysteresis h({0, 100, 200, 300}, 5);
    h.reset(50);
    TEST_ASSERT_EQUAL_INT(0, h.get());

    // Values within level 0's range should not cause transition
    TEST_ASSERT_EQUAL_INT(0, h.update(10));
    TEST_ASSERT_EQUAL_INT(0, h.update(50));
    TEST_ASSERT_EQUAL_INT(0, h.update(99));
}

void test_level_stable_within_margin_band(void) {
    Hysteresis h({0, 100, 200, 300}, 5);
    h.reset(50); // Start at level 0

    // Value crosses raw threshold (100) but stays within margin (100 + 5 = 105)
    // Should NOT trigger transition due to stickiness
    TEST_ASSERT_EQUAL_INT(0, h.update(102));
    TEST_ASSERT_EQUAL_INT(0, h.update(104));
}

// --- Transition tests ---

void test_transition_above_margin(void) {
    Hysteresis h({0, 100, 200, 300}, 5);
    h.reset(50); // Start at level 0

    // Value exceeds upper threshold + margin (100 + 5 = 105)
    TEST_ASSERT_EQUAL_INT(1, h.update(106));
}

void test_transition_below_margin(void) {
    Hysteresis h({0, 100, 200, 300}, 5);
    h.reset(150); // Start at level 1

    // Value drops below lower threshold - margin (100 - 5 = 95)
    TEST_ASSERT_EQUAL_INT(0, h.update(94));
}

void test_transition_multiple_levels(void) {
    Hysteresis h({0, 100, 200, 300}, 5);
    h.reset(50); // Start at level 0

    // Jump directly to level 2 range
    TEST_ASSERT_EQUAL_INT(2, h.update(250));
}

// --- Reset tests ---

void test_reset_finds_correct_level(void) {
    Hysteresis h({0, 100, 200, 300}, 5);

    TEST_ASSERT_EQUAL_INT(0, h.reset(50));
    TEST_ASSERT_EQUAL_INT(1, h.reset(150));
    TEST_ASSERT_EQUAL_INT(2, h.reset(250));
}

void test_reset_ignores_previous_state(void) {
    Hysteresis h({0, 100, 200, 300}, 5);
    h.reset(250); // Level 2
    TEST_ASSERT_EQUAL_INT(2, h.get());

    // Reset to level 0 regardless of current state
    TEST_ASSERT_EQUAL_INT(0, h.reset(50));
}

// --- Edge cases ---

void test_value_at_exact_threshold(void) {
    Hysteresis h({0, 100, 200, 300}, 5);

    // Value exactly at threshold boundary
    TEST_ASSERT_EQUAL_INT(0, h.reset(100));
    TEST_ASSERT_EQUAL_INT(1, h.reset(200));
}

void test_value_beyond_max(void) {
    Hysteresis h({0, 100, 200, 300}, 5);

    // Value beyond maximum threshold - should clamp to last level
    int level = h.reset(350);
    TEST_ASSERT_EQUAL_INT(2, level);
}

void test_value_below_min(void) {
    Hysteresis h({0, 100, 200, 300}, 5);

    // Value at or below minimum threshold - should be level 0
    TEST_ASSERT_EQUAL_INT(0, h.reset(0));
}

void test_single_level(void) {
    Hysteresis h({0, 100}, 5);

    // Only one level exists
    TEST_ASSERT_EQUAL_INT(0, h.reset(50));
    TEST_ASSERT_EQUAL_INT(0, h.update(99));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();

    RUN_TEST(test_level_stable_within_range);
    RUN_TEST(test_level_stable_within_margin_band);
    RUN_TEST(test_transition_above_margin);
    RUN_TEST(test_transition_below_margin);
    RUN_TEST(test_transition_multiple_levels);
    RUN_TEST(test_reset_finds_correct_level);
    RUN_TEST(test_reset_ignores_previous_state);
    RUN_TEST(test_value_at_exact_threshold);
    RUN_TEST(test_value_beyond_max);
    RUN_TEST(test_value_below_min);
    RUN_TEST(test_single_level);

    return UNITY_END();
}
