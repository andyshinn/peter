#include "PeterLeds.h"

#ifndef LED_STATE_ON
#define LED_STATE_ON 1
#endif

static constexpr unsigned long GREEN_PULSE_MS = 80;
static constexpr unsigned long BLUE_HEARTBEAT_PERIOD_MS = 5000;
static constexpr unsigned long BLUE_BLINK_MS = 80;

void PeterLeds::writeGreen(bool on) {
#ifdef LED_GREEN
    if (LED_GREEN >= 0) {
        digitalWrite(LED_GREEN, on ? LED_STATE_ON : !LED_STATE_ON);
    }
    _green_on = on;
#endif
}

void PeterLeds::writeBlue(bool on) {
#ifdef PETER_LED_BLUE
    if (PETER_LED_BLUE >= 0) {
        digitalWrite(PETER_LED_BLUE, on ? LED_STATE_ON : !LED_STATE_ON);
    }
    _blue_on = on;
#endif
}

void PeterLeds::begin() {
#ifdef LED_GREEN
    if (LED_GREEN >= 0) pinMode(LED_GREEN, OUTPUT);
#endif
#ifdef PETER_LED_BLUE
    if (PETER_LED_BLUE >= 0) pinMode(PETER_LED_BLUE, OUTPUT);
#endif
    // Deliberately do NOT touch LED_RED — it is owned by MeshCore via P_LORA_TX_LED.
    writeGreen(false);
    writeBlue(false);
    _next_blue_blink_at = millis() + BLUE_HEARTBEAT_PERIOD_MS;
}

void PeterLeds::loop() {
    unsigned long now = millis();

    if (_green_on && now >= _green_off_at) writeGreen(false);

    if (_held_long) {
        if (!_blue_on) writeBlue(true);
        return;
    }

    if (!_repeating_enabled) {
        if (_blue_on) writeBlue(false);
        return;
    }

    // Heartbeat: ~80ms blink every BLUE_HEARTBEAT_PERIOD_MS
    if (_blue_on) {
        if (now - _next_blue_blink_at >= BLUE_BLINK_MS) {
            writeBlue(false);
            _next_blue_blink_at = now + BLUE_HEARTBEAT_PERIOD_MS;
        }
    } else if ((long)(now - _next_blue_blink_at) >= 0) {
        writeBlue(true);
    }
}

void PeterLeds::onRx() {
    writeGreen(true);
    _green_off_at = millis() + GREEN_PULSE_MS;
}

void PeterLeds::onAdvertSent() {
    // No LED behavior tied to self-advertisements; UI handles its own "Advert sent" toast.
}

void PeterLeds::setButtonHeldLong(bool held) {
    _held_long = held;
    if (!held && _blue_on && !_repeating_enabled) writeBlue(false);
}

void PeterLeds::allOff() {
    writeGreen(false);
    writeBlue(false);
}
