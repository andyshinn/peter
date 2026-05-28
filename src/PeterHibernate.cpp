#include "PeterHibernate.h"
#include <Arduino.h>

#ifdef NRF52_PLATFORM
extern "C" {
    uint32_t sd_power_system_off(void);
    uint32_t sd_softdevice_is_enabled(uint8_t* p_softdevice_enabled);
}
#endif

void PeterHibernate::enter(PeterMesh& mesh, PeterLeds& leds
#ifdef DISPLAY_CLASS
                          , DisplayDriver& display
#endif
) {
    mesh.savePrefs();
    mesh.savePeterPrefs();

#ifdef DISPLAY_CLASS
    display.startFrame();
    display.setColor(DisplayDriver::YELLOW);
    display.setTextSize(2);
    display.setCursor(0, 22);
    display.print("Hibernating...");
    display.endFrame();
    delay(500);
    display.turnOff();
#endif

    leds.allOff();

    // Radio off: drive NSS / RXEN to safe state. RadioLib doesn't expose a
    // portable sleep() from here cleanly without the radio_driver handle;
    // System OFF on nRF52 will cut power and reset on wake regardless.

#ifdef NRF52_PLATFORM
    uint8_t sd_enabled = 0;
    sd_softdevice_is_enabled(&sd_enabled);
    if (sd_enabled) {
        sd_power_system_off();
    } else {
        NRF_POWER->SYSTEMOFF = 1;
    }
    while (1) {}  // unreachable
#else
    while (1) { delay(1000); }
#endif
}
