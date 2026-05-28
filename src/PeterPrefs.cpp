#include "PeterPrefs.h"

bool PeterPrefs::loadFromBuffer(const uint8_t* buf, size_t len) {
    if (len < 5 || buf[0] != CURRENT_VERSION) {
        *this = PeterPrefs{};   // revert to defaults
        return false;
    }
    repeating_enabled    = buf[1] != 0;
    screen_sleep_enabled = buf[2] != 0;
    screen_sleep_secs    = (uint16_t)buf[3] | ((uint16_t)buf[4] << 8);
    return true;
}

size_t PeterPrefs::saveToBuffer(uint8_t* buf, size_t cap) const {
    if (cap < 5) return 0;
    buf[0] = CURRENT_VERSION;
    buf[1] = repeating_enabled ? 1 : 0;
    buf[2] = screen_sleep_enabled ? 1 : 0;
    buf[3] = (uint8_t)(screen_sleep_secs & 0xff);
    buf[4] = (uint8_t)((screen_sleep_secs >> 8) & 0xff);
    return 5;
}

#ifndef UNIT_TEST
#include <Arduino.h>
using namespace Adafruit_LittleFS_Namespace;

bool PeterPrefs::loadFromFile(PETER_FILESYSTEM* fs, const char* path) {
    auto f = fs->open(path);
    if (!f) { *this = PeterPrefs{}; return false; }
    uint8_t buf[16];
    size_t n = f.read(buf, sizeof(buf));
    f.close();
    if (!loadFromBuffer(buf, n)) return false;
    return true;
}

bool PeterPrefs::saveToFile(PETER_FILESYSTEM* fs, const char* path) const {
    uint8_t buf[16];
    size_t n = saveToBuffer(buf, sizeof(buf));
    fs->remove(path);
    auto f = fs->open(path, FILE_O_WRITE);
    if (!f) return false;
    bool ok = f.write(buf, n) == n;
    f.close();
    return ok;
}
#endif
