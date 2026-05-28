#include "PeterUI.h"
#include "PeterHibernate.h"

#ifdef DISPLAY_CLASS

#ifndef PIN_USER_BTN
#error "PeterUI requires PIN_USER_BTN to be defined"
#endif

#ifndef USER_BTN_PRESSED
#define USER_BTN_PRESSED LOW
#endif

#define BOOT_SCREEN_MILLIS  4000
#define LONG_PRESS_MS       800

// MomentaryButton constructor args: pin, long-press threshold (ms),
// reverse polarity (true = active-low: LOW means pressed),
// enable internal pull resistor (true = pull-up for active-low buttons).
// Both Ikoka variants tie PIN_USER_BTN=D0 to ground when pressed,
// so we need active-low with internal pull-up.
PeterUI::PeterUI(DisplayDriver& display, PeterMesh& mesh, PeterLeds& leds)
    : _display(display),
      _mesh(mesh),
      _leds(leds),
      _button(PIN_USER_BTN, LONG_PRESS_MS, /*reverse=*/true, /*pulldownup=*/true) {}

void PeterUI::begin(const char* build_date, const char* firmware_version) {
    _button.begin();
    _display.turnOn();
    _screen_on = true;
    _boot_until = millis() + BOOT_SCREEN_MILLIS;
    _auto_off_at = millis() + autoOffMs();
    _next_refresh = 0;

    char tmp[48];
    strncpy(tmp, firmware_version, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = 0;
    char* dash = strchr(tmp, '-');
    if (dash) *dash = 0;
    snprintf(_version_info, sizeof(_version_info), "%s (%s)", tmp, build_date);
}

unsigned long PeterUI::autoOffMs() const {
    uint16_t secs = _mesh.getPeterPrefs().screen_sleep_secs;
    if (secs == 0) secs = 20;       // safety: never 0
    if (secs > 600) secs = 600;     // safety cap: 10 min
    return (unsigned long)secs * 1000UL;
}

void PeterUI::wakeScreen() {
    _display.turnOn();
    _screen_on = true;
    _auto_off_at = millis() + autoOffMs();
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
            _auto_off_at = millis() + autoOffMs();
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
    uint16_t mv = board.getBattMilliVolts();
    snprintf(buf, sizeof(buf), "%u mV", (unsigned)mv);
    uint16_t w = _display.getTextWidth(buf);
    _display.setCursor(_display.width() - w, 0);
    _display.print(buf);
    _display.setColor(DisplayDriver::LIGHT);
}

void PeterUI::renderBoot() {
    _display.setColor(DisplayDriver::LIGHT);
    _display.setTextSize(2);
    const char* name = "peter";
    uint16_t w = _display.getTextWidth(name);
    _display.setCursor((_display.width() - w) / 2, 6);
    _display.print(name);
    _display.setTextSize(1);
    char vbuf[64];
#ifdef FIRMWARE_GIT_SHA
    snprintf(vbuf, sizeof(vbuf), "%s-%s", _version_info, FIRMWARE_GIT_SHA);
#else
    snprintf(vbuf, sizeof(vbuf), "%s", _version_info);
#endif
    w = _display.getTextWidth(vbuf);
    _display.setCursor((_display.width() - w) / 2, 30);
    _display.print(vbuf);
    const char* role = "< Repeater >";
    w = _display.getTextWidth(role);
    _display.setCursor((_display.width() - w) / 2, 44);
    _display.print(role);
}

void PeterUI::renderHome() {
    char buf[24];
    const NodePrefs* np = _mesh.getNodePrefs();
    renderStatusBar(np->node_name);

    _display.setTextSize(2);
    _display.setCursor(0, 14);
    if (_mesh.isRepeatingEnabled()) {
        _display.setColor(DisplayDriver::GREEN);
        _display.print("REPEAT");
    } else {
        _display.setColor(DisplayDriver::YELLOW);
        _display.print("PAUSED");
    }
    _display.setColor(DisplayDriver::LIGHT);
    _display.setTextSize(1);

    uint32_t up_secs = _mesh.getTotalUpTimeSecs();
    if (up_secs == 0) up_secs = millis() / 1000UL;  // fallback before mesh has accumulated time
    uint32_t d = up_secs / 86400UL;
    uint32_t h = (up_secs / 3600UL) % 24;
    snprintf(buf, sizeof(buf), "UP    %ud %uh", (unsigned)d, (unsigned)h);
    _display.setCursor(0, 36); _display.print(buf);

    snprintf(buf, sizeof(buf), "RX/TX %lu/%lu",
             (unsigned long)_mesh.getPacketsRecv(),
             (unsigned long)_mesh.getPacketsSent());
    _display.setCursor(0, 46); _display.print(buf);

    snprintf(buf, sizeof(buf), "QUEUE %u", (unsigned)_mesh.getTxQueueLen());
    _display.setCursor(0, 56); _display.print(buf);
}

void PeterUI::renderRadio() {
    char buf[24];
    renderStatusBar("RADIO");
    const NodePrefs* np = _mesh.getNodePrefs();

    snprintf(buf, sizeof(buf), "FREQ   %06.3f", np->freq);
    _display.setCursor(0, 12); _display.print(buf);

    snprintf(buf, sizeof(buf), "SF/CR  %u / %u", (unsigned)np->sf, (unsigned)np->cr);
    _display.setCursor(0, 22); _display.print(buf);

    snprintf(buf, sizeof(buf), "BW/PW  %u / %ddBm",
             (unsigned)np->bw, (int)np->tx_power_dbm);
    _display.setCursor(0, 32); _display.print(buf);

    if (_mesh.getEmaRssi() < 0.0f) {
        snprintf(buf, sizeof(buf), "RX     %+.0f / %+.1f",
                 _mesh.getEmaRssi(), _mesh.getEmaSnr());
    } else {
        snprintf(buf, sizeof(buf), "RX     --");
    }
    _display.setCursor(0, 42); _display.print(buf);

    snprintf(buf, sizeof(buf), "NOISE  %d dBm", (int)_mesh.getNoiseFloor());
    _display.setCursor(0, 52); _display.print(buf);
}

void PeterUI::renderStats() {
    char buf[28];
    renderStatusBar("STATS");

    snprintf(buf, sizeof(buf), "FLOOD R/S %u/%u",
             (unsigned)_mesh.getFloodRecv(), (unsigned)_mesh.getFloodSent());
    _display.setCursor(0, 12); _display.print(buf);

    snprintf(buf, sizeof(buf), "DIRECT R/S %u/%u",
             (unsigned)_mesh.getDirectRecv(), (unsigned)_mesh.getDirectSent());
    _display.setCursor(0, 22); _display.print(buf);

    snprintf(buf, sizeof(buf), "DUPS f/d %u/%u",
             (unsigned)_mesh.getDupsFlood(), (unsigned)_mesh.getDupsDirect());
    _display.setCursor(0, 32); _display.print(buf);

    snprintf(buf, sizeof(buf), "ERR     %u",
             (unsigned)_mesh.getErrEvents());
    _display.setCursor(0, 42); _display.print(buf);

    uint32_t up = _mesh.getTotalUpTimeSecs();
    uint32_t air = _mesh.getTotalAirTimeSecs();
    float pct = (up > 0) ? (100.0f * air / up) : 0.0f;
    snprintf(buf, sizeof(buf), "AIRTIME %.1f %%", pct);
    _display.setCursor(0, 52); _display.print(buf);
}
void PeterUI::renderNeighbors() {
    char buf[28];
    snprintf(buf, sizeof(buf), "NEIGHBORS %u", (unsigned)_mesh.getNeighborCount());
    renderStatusBar(buf);

#if MAX_NEIGHBOURS
    const NeighbourInfo* arr = _mesh.getNeighbours();
    int picked[4] = {-1, -1, -1, -1};
    for (int rank = 0; rank < 4; rank++) {
        int best = -1;
        for (int i = 0; i < _mesh.getMaxNeighbours(); i++) {
            if (arr[i].advert_timestamp == 0) continue;
            bool already = false;
            for (int p : picked) if (p == i) { already = true; break; }
            if (already) continue;
            if (best == -1 || arr[i].heard_timestamp > arr[best].heard_timestamp) best = i;
        }
        picked[rank] = best;
    }

    int y = 14;
    for (int rank = 0; rank < 4; rank++) {
        int i = picked[rank];
        if (i < 0) break;
        char prefix[5];
        snprintf(prefix, sizeof(prefix), "%02x%02x",
                 arr[i].id.pub_key[0], arr[i].id.pub_key[1]);
        float snr = arr[i].snr / 4.0f;
        uint32_t now = _mesh.getCurrentRtcTime();
        uint32_t age = now > arr[i].heard_timestamp ? now - arr[i].heard_timestamp : 0;
        if (age >= 3600) {
            snprintf(buf, sizeof(buf), "%s %+.1f %luh", prefix, snr, (unsigned long)(age / 3600));
        } else {
            snprintf(buf, sizeof(buf), "%s %+.1f %lum", prefix, snr, (unsigned long)(age / 60));
        }
        _display.setCursor(0, y); _display.print(buf);
        y += 10;
    }
#endif
}

void PeterUI::renderSleep() {
    char buf[24];
    renderStatusBar("SCREEN SLEEP");
    _display.setTextSize(2);
    _display.setCursor(0, 14);
    if (_mesh.getPeterPrefs().screen_sleep_enabled) {
        _display.setColor(DisplayDriver::GREEN);
        _display.print("ENABLED");
    } else {
        _display.setColor(DisplayDriver::YELLOW);
        _display.print("DISABLED");
    }
    _display.setColor(DisplayDriver::LIGHT);
    _display.setTextSize(1);

    snprintf(buf, sizeof(buf), "Auto-off  %u s", (unsigned)_mesh.getPeterPrefs().screen_sleep_secs);
    _display.setCursor(0, 36); _display.print(buf);
    _display.setCursor(0, 46); _display.print("Long-press to toggle");
}

void PeterUI::renderPower() {
    renderStatusBar("POWER");
    _display.setTextSize(2);
    _display.setColor(DisplayDriver::YELLOW);
    _display.setCursor(0, 14);
    _display.print("HIBERNATE?");
    _display.setColor(DisplayDriver::LIGHT);
    _display.setTextSize(1);
    _display.setCursor(0, 36); _display.print("Long-press to confirm");
    _display.setCursor(0, 46); _display.print("Wake by reset button");
}

void PeterUI::renderToast() {
    _display.setColor(DisplayDriver::LIGHT);
    _display.setCursor(0, _display.height() - 8);
    _display.print(_toast_buf);
}

void PeterUI::dispatchLong() {
    switch (_screen) {
        case SCREEN_HOME:
            _mesh.sendSelfAdvertisement(500, /*flood=*/true);
            showToast("Flood advert", 1500);
            break;
        case SCREEN_RADIO: {
            bool now = !_mesh.isRepeatingEnabled();
            _mesh.setRepeatingEnabled(now);
            _leds.setRepeatingEnabled(now);
            showToast(now ? "Repeating ON" : "Repeating OFF", 1500);
            break;
        }
        case SCREEN_STATS:
            _mesh.clearStats();
            _mesh.resetEmaStats();
            showToast("Stats cleared", 1500);
            break;
        case SCREEN_NEIGHBORS:
            _mesh.pruneStaleNeighbors(24UL * 3600UL);
            showToast("Pruned >24h", 1500);
            break;
        case SCREEN_SLEEP: {
            bool now = !_mesh.getPeterPrefs().screen_sleep_enabled;
            _mesh.setScreenSleepEnabled(now);
            showToast(now ? "Sleep ON" : "Sleep OFF", 1500);
            break;
        }
        case SCREEN_POWER:
            PeterHibernate::enter(_mesh, _leds, _display);
            break;  // unreachable
        default:
            break;
    }
}

#endif // DISPLAY_CLASS
