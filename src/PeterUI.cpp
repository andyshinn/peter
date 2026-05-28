#include "PeterUI.h"

#ifdef DISPLAY_CLASS

#ifndef PIN_USER_BTN
#error "PeterUI requires PIN_USER_BTN to be defined"
#endif

#ifndef USER_BTN_PRESSED
#define USER_BTN_PRESSED LOW
#endif

#define BOOT_SCREEN_MILLIS  4000
#define DEFAULT_AUTO_OFF_MS 20000UL
#define LONG_PRESS_MS       800

// MomentaryButton constructor args: pin, long-press threshold (ms),
// reverse polarity (false = active-low), enable internal pull-up.
// Both Ikoka variants tie PIN_USER_BTN=D0 to ground when pressed and rely
// on the MCU's internal pull-up.
PeterUI::PeterUI(DisplayDriver& display, PeterMesh& mesh, PeterLeds& leds)
    : _display(display),
      _mesh(mesh),
      _leds(leds),
      _button(PIN_USER_BTN, LONG_PRESS_MS, /*reverse=*/false, /*pulldownup=*/true) {}

void PeterUI::begin(const char* build_date, const char* firmware_version) {
    _button.begin();
    _display.turnOn();
    _screen_on = true;
    _boot_until = millis() + BOOT_SCREEN_MILLIS;
    _auto_off_at = millis() + DEFAULT_AUTO_OFF_MS;
    _next_refresh = 0;

    char tmp[48];
    strncpy(tmp, firmware_version, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = 0;
    char* dash = strchr(tmp, '-');
    if (dash) *dash = 0;
    snprintf(_version_info, sizeof(_version_info), "%s (%s)", tmp, build_date);
}

void PeterUI::wakeScreen() {
    _display.turnOn();
    _screen_on = true;
    _auto_off_at = millis() + DEFAULT_AUTO_OFF_MS;
    _next_refresh = 0;
}

void PeterUI::sleepScreen() {
    _display.turnOff();
    _screen_on = false;
}

void PeterUI::showToast(const char* msg, unsigned long duration_ms) {
    if (msg) {
        strncpy(_toast_buf, msg, sizeof(_toast_buf) - 1);
        _toast_buf[sizeof(_toast_buf) - 1] = 0;
        _toast_active = true;
    }
    _toast_until = millis() + duration_ms;
    _next_refresh = 0;
}

void PeterUI::onRx() {
    // Force a refresh on the next loop iteration, but do NOT wake the display.
    // A repeater receiving traffic shouldn't flash on every packet — LED scheme
    // handles activity indication; display stays asleep until user button press.
    _next_refresh = 0;
}

void PeterUI::onAdvertSent() {
    showToast("Advert sent", 1500);
}

void PeterUI::loop() {
    // Wake-press detection: if display off and button pressed, wake and mark
    // the active press as wake-only (swallow its eventual event).
    if (!_screen_on) {
        if (_button.isPressed()) {
            _wake_press_active = true;
            wakeScreen();
        }
    }

    // Drain button events
    int evt = _button.check();
    if (evt != BUTTON_EVENT_NONE) {
        if (_wake_press_active) {
            // Swallow the event produced by the wake-press regardless of type
            // (CLICK, DOUBLE_CLICK, or LONG_PRESS). Verified safe: MomentaryButton
            // zeros its down_at timestamp when LONG_PRESS fires, so the eventual
            // release does not generate a phantom CLICK on the second iteration.
            _wake_press_active = false;
        } else if (millis() < _boot_until) {
            // During boot splash, any press skips to home
            _boot_until = millis();
        } else {
            _auto_off_at = millis() + DEFAULT_AUTO_OFF_MS;
            switch (evt) {
                case BUTTON_EVENT_CLICK:
                    _screen = (Screen)((_screen + 1) % SCREEN_COUNT);
                    break;
                case BUTTON_EVENT_DOUBLE_CLICK:
                    _screen = (Screen)((_screen + SCREEN_COUNT - 1) % SCREEN_COUNT);
                    break;
                case BUTTON_EVENT_LONG_PRESS:
                    dispatchLong();
                    break;
                default:
                    break;
            }
        }
    }

    // BLUE solid during long-range hold
    _leds.setButtonHeldLong(_button.isPressed());

    // Auto-sleep
    if (_screen_on
        && _mesh.getPeterPrefs().screen_sleep_enabled
        && millis() >= _auto_off_at) {
        sleepScreen();
    }

    // Render
    if (_screen_on && millis() >= _next_refresh) {
        _display.startFrame();
        if (millis() < _boot_until) {
            renderBoot();
        } else {
            switch (_screen) {
                case SCREEN_HOME:      renderHome();      break;
                case SCREEN_RADIO:     renderRadio();     break;
                case SCREEN_STATS:     renderStats();     break;
                case SCREEN_NEIGHBORS: renderNeighbors(); break;
                case SCREEN_SLEEP:     renderSleep();     break;
                case SCREEN_POWER:     renderPower();     break;
                default: break;
            }
            if (_toast_active && millis() < _toast_until) {
                renderToast();
            } else if (_toast_active && millis() >= _toast_until) {
                _toast_active = false;
            }
        }
        _display.endFrame();
        _next_refresh = millis() + 250;  // 4Hz; events bump to 0 which means refresh next loop
    }
}

void PeterUI::renderStatusBar(const char* title) {
    char buf[24];
    _display.setColor(DisplayDriver::GREEN);
    _display.setTextSize(1);
    _display.setCursor(0, 0);
    _display.print(title);
    uint16_t batt_mv = 0;  // placeholder until Task 8 wires it to board
    snprintf(buf, sizeof(buf), "%4u mV", batt_mv);
    uint16_t w = _display.getTextWidth(buf);
    _display.setCursor(_display.width() - w, 0);
    _display.print(buf);
}

void PeterUI::renderBoot() {
    _display.setColor(DisplayDriver::LIGHT);
    _display.setTextSize(2);
    const char* name = "peter";
    uint16_t w = _display.getTextWidth(name);
    _display.setCursor((_display.width() - w) / 2, 6);
    _display.print(name);
    _display.setTextSize(1);
    w = _display.getTextWidth(_version_info);
    _display.setCursor((_display.width() - w) / 2, 30);
    _display.print(_version_info);
    const char* role = "< Repeater >";
    w = _display.getTextWidth(role);
    _display.setCursor((_display.width() - w) / 2, 44);
    _display.print(role);
}

void PeterUI::renderHome()      { renderStatusBar("HOME"); }
void PeterUI::renderRadio()     { renderStatusBar("RADIO"); }
void PeterUI::renderStats()     { renderStatusBar("STATS"); }
void PeterUI::renderNeighbors() { renderStatusBar("NEIGHBORS"); }
void PeterUI::renderSleep()     { renderStatusBar("SCREEN SLEEP"); }
void PeterUI::renderPower()     { renderStatusBar("POWER"); }

void PeterUI::renderToast() {
    _display.setColor(DisplayDriver::LIGHT);
    _display.setCursor(0, _display.height() - 8);
    _display.print(_toast_buf);
}

void PeterUI::dispatchLong() {
    // Stubbed here; populated in Task 10.
}

#endif // DISPLAY_CLASS
