#pragma once
#include <stdint.h>
#include <stddef.h>

#ifndef UNIT_TEST
#if defined(ESP32) || defined(ESP8266)
#  include <FS.h>
#  define PETER_FILESYSTEM  fs::FS
#elif defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
#  include <Adafruit_LittleFS.h>
   using namespace Adafruit_LittleFS_Namespace;
#  define PETER_FILESYSTEM  Adafruit_LittleFS
#else
#  error "PeterPrefs: unsupported platform — define a PETER_FILESYSTEM type"
#endif
#endif  // !UNIT_TEST

struct PeterPrefs {
    static constexpr uint8_t CURRENT_VERSION = 1;

    bool repeating_enabled       = true;
    bool screen_sleep_enabled    = true;
    uint16_t screen_sleep_secs   = 20;

    void loadFromBuffer(const uint8_t* buf, size_t len);
    size_t saveToBuffer(uint8_t* buf, size_t cap) const;

#ifndef UNIT_TEST
    bool loadFromFile(PETER_FILESYSTEM* fs, const char* path);
    bool saveToFile(PETER_FILESYSTEM* fs, const char* path) const;
#endif
};
