#pragma once
#include <Arduino.h>
#include "IPeterEvents.h"

class PeterLeds : public IPeterEvents {
    bool _repeating_enabled = true;
    bool _held_long = false;
    unsigned long _green_off_at = 0;
    unsigned long _next_blue_blink_at = 0;
    bool _blue_on = false;
    bool _green_on = false;

    void writeGreen(bool on);
    void writeBlue(bool on);

public:
    void begin();
    void loop();
    void onRx() override;
    void onAdvertSent() override;

    void setRepeatingEnabled(bool enabled) { _repeating_enabled = enabled; }
    void setButtonHeldLong(bool held);
    void allOff();
};
