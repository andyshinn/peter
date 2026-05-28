#include <unity.h>
#include "PeterPrefs.h"

void setUp() {}
void tearDown() {}

void test_defaults_when_buffer_invalid() {
    PeterPrefs prefs;
    uint8_t empty[64] = {0};
    TEST_ASSERT_FALSE(prefs.loadFromBuffer(empty, 0));  // empty buffer -> defaults
    TEST_ASSERT_TRUE(prefs.repeating_enabled);
    TEST_ASSERT_TRUE(prefs.screen_sleep_enabled);
    TEST_ASSERT_EQUAL_UINT16(20, prefs.screen_sleep_secs);
}

void test_round_trip() {
    PeterPrefs orig;
    orig.repeating_enabled = false;
    orig.screen_sleep_enabled = false;
    orig.screen_sleep_secs = 45;

    uint8_t buf[64];
    size_t n = orig.saveToBuffer(buf, sizeof(buf));
    TEST_ASSERT_EQUAL(5, n);

    PeterPrefs loaded;
    TEST_ASSERT_TRUE(loaded.loadFromBuffer(buf, n));
    TEST_ASSERT_FALSE(loaded.repeating_enabled);
    TEST_ASSERT_FALSE(loaded.screen_sleep_enabled);
    TEST_ASSERT_EQUAL_UINT16(45, loaded.screen_sleep_secs);
}

void test_version_mismatch_reverts_to_defaults() {
    uint8_t buf[64] = {0};
    buf[0] = 99;  // bogus version
    buf[1] = 0;   // repeating_enabled = false
    buf[2] = 0;   // screen_sleep_enabled = false
    buf[3] = 100; buf[4] = 0;  // screen_sleep_secs = 100

    PeterPrefs prefs;
    TEST_ASSERT_FALSE(prefs.loadFromBuffer(buf, 16));
    TEST_ASSERT_TRUE(prefs.repeating_enabled);
    TEST_ASSERT_TRUE(prefs.screen_sleep_enabled);
    TEST_ASSERT_EQUAL_UINT16(20, prefs.screen_sleep_secs);
}

void test_truncated_buffer_reverts_to_defaults() {
    uint8_t buf[4] = {
        PeterPrefs::CURRENT_VERSION,  // valid version
        0, 0, 99,                      // valid bytes
    };
    PeterPrefs prefs;
    TEST_ASSERT_FALSE(prefs.loadFromBuffer(buf, 4));  // len == 4, just short
    TEST_ASSERT_TRUE(prefs.repeating_enabled);
    TEST_ASSERT_TRUE(prefs.screen_sleep_enabled);
    TEST_ASSERT_EQUAL_UINT16(20, prefs.screen_sleep_secs);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_defaults_when_buffer_invalid);
    RUN_TEST(test_round_trip);
    RUN_TEST(test_version_mismatch_reverts_to_defaults);
    RUN_TEST(test_truncated_buffer_reverts_to_defaults);
    return UNITY_END();
}
