#include <unity.h>
#include "PeterStats.h"

void setUp() {}
void tearDown() {}

void test_initial_state_is_unset() {
    EmaTracker ema(0.125f);
    TEST_ASSERT_FALSE(ema.hasSample());
}

void test_first_sample_initializes() {
    EmaTracker ema(0.125f);
    ema.add(-90.0f);
    TEST_ASSERT_TRUE(ema.hasSample());
    TEST_ASSERT_EQUAL_FLOAT(-90.0f, ema.value());
}

void test_converges_toward_input() {
    EmaTracker ema(0.5f);  // aggressive alpha for fast test
    ema.add(-100.0f);
    for (int i = 0; i < 20; i++) ema.add(-80.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, -80.0f, ema.value());
}

void test_reset_clears_sample_flag() {
    EmaTracker ema(0.125f);
    ema.add(-90.0f);
    ema.reset();
    TEST_ASSERT_FALSE(ema.hasSample());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_initial_state_is_unset);
    RUN_TEST(test_first_sample_initializes);
    RUN_TEST(test_converges_toward_input);
    RUN_TEST(test_reset_clears_sample_flag);
    return UNITY_END();
}
