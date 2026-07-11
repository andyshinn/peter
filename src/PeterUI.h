#pragma once
#include <Arduino.h>
#include <helpers/ui/MomentaryButton.h>
#include "IPeterEvents.h"
#include "PeterMesh.h"
#include "PeterLeds.h"

#ifdef DISPLAY_CLASS
#include <helpers/ui/DisplayDriver.h>

class PeterUI : public IPeterEvents {
public:
    enum Screen : uint8_t {
        SCREEN_HOME = 0,
        SCREEN_RADIO,
        SCREEN_MESH,
        SCREEN_STATS,
        SCREEN_NEIGHBORS,
        SCREEN_SLEEP,
        SCREEN_POWER,
        SCREEN_COUNT,
    };

private:
    DisplayDriver& _display;
    PeterMesh& _mesh;
    PeterLeds& _leds;
    MomentaryButton _button;

    Screen _screen = SCREEN_HOME;
    unsigned long _boot_until = 0;
    unsigned long _auto_off_at = 0;
    unsigned long _next_refresh = 0;
    bool _screen_on = false;
    bool _wake_press_active = false;
    char _version_info[24] = {0};
    char _build_date_info[20] = {0};

    // Toast overlay
    unsigned long _toast_until = 0;
    char _toast_buf[32] = {0};
    bool _toast_active = false;

    // Battery rolling average (sampled at ~5s intervals)
    static constexpr uint8_t BATT_SAMPLE_COUNT = 4;
    uint16_t _batt_samples_mv[BATT_SAMPLE_COUNT] = {0};
    uint8_t _batt_sample_idx = 0;
    uint8_t _batt_filled = 0;
    unsigned long _next_batt_sample_ms = 0;

    unsigned long autoOffMs() const;
    void wakeScreen();
    void sleepScreen();
    void renderBoot();
    void renderHome();
    void renderRadio();
    void renderMesh();
    void renderStats();
    void renderNeighbors();
    void renderSleep();
    void renderPower();
    void renderToast();
    void renderStatusBar(const char* title, DisplayDriver::Color title_color = DisplayDriver::GREEN);
    uint16_t avgBattMilliVolts();
    void dispatchLong();

public:
    PeterUI(DisplayDriver& display, PeterMesh& mesh, PeterLeds& leds);
    void begin(const char* build_date, const char* firmware_version);
    void loop();
    void onRx() override;
    void onAdvertSent() override;
    void showToast(const char* msg, unsigned long duration_ms = 1500);
};

#endif // DISPLAY_CLASS
