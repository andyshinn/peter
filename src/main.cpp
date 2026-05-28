#include <Arduino.h>   // needed for PlatformIO
#include <Mesh.h>
#include <Wire.h>

#ifdef NRF52_PLATFORM
#include <bluefruit.h>
#endif

#include "PeterMesh.h"
#include "PeterLeds.h"
#include "PeterUI.h"

// --- debug/self-test patch -------------------------------------------------
// One-shot hardware diagnostic. Runs once at boot before normal init so any
// crashes during radio_init / display init don't hide the readings. Revert
// this block before merging — see debug/self-test branch.
static void peter_self_test() {
  Serial.println();
  Serial.println("===== peter self-test =====");

  // Variant-reported LED config
#ifdef LED_STATE_ON
  Serial.print("LED_STATE_ON = "); Serial.println(LED_STATE_ON);
#endif
#ifdef LED_RED
  Serial.print("LED_RED      = pin "); Serial.println(LED_RED);
#endif
#ifdef LED_GREEN
  Serial.print("LED_GREEN    = pin "); Serial.println(LED_GREEN);
#endif
#ifdef LED_BLUE
  Serial.print("LED_BLUE     = pin "); Serial.println(LED_BLUE);
#endif
#ifdef P_LORA_TX_LED
  Serial.print("P_LORA_TX_LED= pin "); Serial.println(P_LORA_TX_LED);
#endif
#ifdef PIN_USER_BTN
  Serial.print("PIN_USER_BTN = pin "); Serial.println(PIN_USER_BTN);
#endif
#ifdef PIN_WIRE_SDA
  Serial.print("PIN_WIRE_SDA = pin "); Serial.println(PIN_WIRE_SDA);
#endif
#ifdef PIN_WIRE_SCL
  Serial.print("PIN_WIRE_SCL = pin "); Serial.println(PIN_WIRE_SCL);
#endif

  // LED sweep: drive each LED pin ON (per LED_STATE_ON) for 800ms.
  // The three LEDs share one RGB package, so we explicitly drive ALL pins
  // OFF before each blink and add a 1s dark gap after, so the colors are
  // clearly separable visually.
  const int sweep_pins[] = { 11, 12, 13 };
  for (int p : sweep_pins) {
    pinMode(p, OUTPUT);
    digitalWrite(p, !LED_STATE_ON);   // off
  }
  delay(500);   // settling before first blink

  for (int i = 0; i < 3; i++) {
    int pin = sweep_pins[i];

    // Belt-and-suspenders: explicitly drive everything OFF before lighting one
    for (int p : sweep_pins) digitalWrite(p, !LED_STATE_ON);
    delay(50);

    Serial.print("LED sweep: pin "); Serial.print(pin);
    Serial.print(" -> ON (LED_STATE_ON="); Serial.print(LED_STATE_ON); Serial.println(")");
    digitalWrite(pin, LED_STATE_ON);
    delay(800);
    digitalWrite(pin, !LED_STATE_ON);

    // Long dark gap so the user can prepare for the next color
    delay(1000);
  }

  // Final state: all LEDs off
  for (int p : sweep_pins) digitalWrite(p, !LED_STATE_ON);

  // Button: read raw state. With INPUT_PULLUP and an active-low button, this
  // should read HIGH (1) when released. Press and hold while booting to read LOW (0).
#ifdef PIN_USER_BTN
  pinMode(PIN_USER_BTN, INPUT_PULLUP);
  delay(5);
  int btn0 = digitalRead(PIN_USER_BTN);
  Serial.print("PIN_USER_BTN initial read (INPUT_PULLUP) = ");
  Serial.println(btn0);
#endif

  // I2C bus scan. Will discover any I2C device the OLED might actually be at.
  Serial.println("I2C scan...");
  Wire.begin();
  int found = 0;
  for (uint8_t addr = 0x03; addr <= 0x77; addr++) {
    Wire.beginTransmission(addr);
    uint8_t err = Wire.endTransmission();
    if (err == 0) {
      Serial.print("  found device at 0x");
      if (addr < 0x10) Serial.print('0');
      Serial.println(addr, HEX);
      found++;
    }
  }
  if (found == 0) {
    Serial.println("  no I2C devices responded (check wiring or PIN_WIRE_SDA/SCL)");
  } else {
    Serial.print("  total: "); Serial.println(found);
  }

  // Display.begin(): try the SSD1306 init explicitly so we know whether
  // the OLED itself comes up. Print return value and bus state after.
#ifdef DISPLAY_CLASS
  Serial.print("display.begin() ... ");
  bool ok = display.begin();
  Serial.println(ok ? "TRUE (display reports OK)" : "FALSE (display init failed)");
  if (ok) {
    display.startFrame();
    display.setCursor(0, 0);
    display.print("SELFTEST");
    display.endFrame();
    Serial.println("  wrote 'SELFTEST' to the display");
  }
#else
  Serial.println("display: DISPLAY_CLASS not defined for this build");
#endif

  Serial.println("===== self-test done =====");
  Serial.println();
}
// --- end debug/self-test ---------------------------------------------------

StdRNG fast_rng;
SimpleMeshTables tables;

PeterMesh the_mesh(board, radio_driver, *new ArduinoMillis(), fast_rng, rtc_clock, tables);

static PeterLeds peter_leds;

#ifdef DISPLAY_CLASS
static PeterUI peter_ui(display, the_mesh, peter_leds);
static PeterEventBroadcaster<2> event_bus;
#else
static PeterEventBroadcaster<1> event_bus;
#endif

void halt() {
  while (1) ;
}

static char command[160];

// For power saving
unsigned long lastActive = 0; // mark last active time
unsigned long nextSleepinSecs = 120; // next sleep in seconds. The first sleep (if enabled) is after 2 minutes from boot

#if defined(PIN_USER_BTN) && defined(_SEEED_SENSECAP_SOLAR_H_)
static unsigned long userBtnDownAt = 0;
#define USER_BTN_HOLD_OFF_MILLIS 1500
#endif

void setup() {
  Serial.begin(115200);

  // Disable Bluefruit's auto-toggle of LED_BLUE used for DFU/conn indication.
  // Even if our project's variant.h sets LED_BLUE=-1, the BSP's bluefruit.cpp
  // may have been compiled with LED_BLUE=12 baked in. This API call mutates
  // the runtime _led_conn flag and stops the timer callback from toggling.
#ifdef NRF52_PLATFORM
  Bluefruit.autoConnLed(false);
#endif

  // Boot countdown — printing once per second so once the host's USB CDC
  // enumerates, the operator sees the device is alive and has a clear cue
  // for when the self-test will run.
  for (int i = 10; i > 0; i--) {
    Serial.print("peter debug boot... ");
    Serial.print(i);
    Serial.println("s to self-test");
    delay(1000);
  }

  peter_self_test();

  board.begin();

#if defined(MESH_DEBUG) && defined(NRF52_PLATFORM)
  // give some extra time for serial to settle so
  // boot debug messages can be seen on terminal
  delay(5000);
#endif

  // For power saving
  lastActive = millis(); // mark last active time since boot

  if (!radio_init()) {
    MESH_DEBUG_PRINTLN("Radio init failed!");
    halt();
  }

  fast_rng.begin(radio_get_rng_seed());

  FILESYSTEM* fs;
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  InternalFS.begin();
  fs = &InternalFS;
  IdentityStore store(InternalFS, "");
#elif defined(ESP32)
  SPIFFS.begin(true);
  fs = &SPIFFS;
  IdentityStore store(SPIFFS, "/identity");
#elif defined(RP2040_PLATFORM)
  LittleFS.begin();
  fs = &LittleFS;
  IdentityStore store(LittleFS, "/identity");
  store.begin();
#else
  #error "need to define filesystem"
#endif
  if (!store.load("_main", the_mesh.self_id)) {
    MESH_DEBUG_PRINTLN("Generating new keypair");
    the_mesh.self_id = radio_new_identity();   // create new random identity
    int count = 0;
    while (count < 10 && (the_mesh.self_id.pub_key[0] == 0x00 || the_mesh.self_id.pub_key[0] == 0xFF)) {  // reserved id hashes
      the_mesh.self_id = radio_new_identity(); count++;
    }
    store.save("_main", the_mesh.self_id);
  }

  Serial.print("Repeater ID: ");
  mesh::Utils::printHex(Serial, the_mesh.self_id.pub_key, PUB_KEY_SIZE); Serial.println();

  command[0] = 0;

  sensors.begin();

  the_mesh.begin(fs);

  peter_leds.begin();
  peter_leds.setRepeatingEnabled(the_mesh.isRepeatingEnabled());
  event_bus.add(&peter_leds);
#ifdef DISPLAY_CLASS
  peter_ui.begin(FIRMWARE_BUILD_DATE, FIRMWARE_VERSION);
  event_bus.add(&peter_ui);
#endif
  the_mesh.setEventListener(&event_bus);

  // send out initial zero hop Advertisement to the mesh
#if ENABLE_ADVERT_ON_BOOT == 1
  the_mesh.sendSelfAdvertisement(16000, false);
#endif
}

void loop() {
  int len = strlen(command);
  while (Serial.available() && len < sizeof(command)-1) {
    char c = Serial.read();
    if (c != '\n') {
      command[len++] = c;
      command[len] = 0;
      Serial.print(c);
    }
    if (c == '\r') break;
  }
  if (len == sizeof(command)-1) {  // command buffer full
    command[sizeof(command)-1] = '\r';
  }

  if (len > 0 && command[len - 1] == '\r') {  // received complete line
    Serial.print('\n');
    command[len - 1] = 0;  // replace newline with C string null terminator
    char reply[160];
    the_mesh.handleCommand(0, command, reply);  // NOTE: there is no sender_timestamp via serial!
    if (reply[0]) {
      Serial.print("  -> "); Serial.println(reply);
    }

    command[0] = 0;  // reset command buffer
  }

#if defined(PIN_USER_BTN) && defined(_SEEED_SENSECAP_SOLAR_H_)
  // Hold the user button to power off the SenseCAP Solar repeater.
  int btnState = digitalRead(PIN_USER_BTN);
  if (btnState == LOW) {
    if (userBtnDownAt == 0) {
      userBtnDownAt = millis();
    } else if ((unsigned long)(millis() - userBtnDownAt) >= USER_BTN_HOLD_OFF_MILLIS) {
      Serial.println("Powering off...");
      board.powerOff();  // does not return
    }
  } else {
    userBtnDownAt = 0;
  }
#endif

  the_mesh.loop();
  peter_leds.loop();
#ifdef DISPLAY_CLASS
  peter_ui.loop();
#endif
  sensors.loop();
  rtc_clock.tick();

  if (the_mesh.getNodePrefs()->powersaving_enabled && !the_mesh.hasPendingWork()) {
    #if defined(NRF52_PLATFORM)
    board.sleep(1800); // nrf ignores seconds param, sleeps whenever possible
    #else
    if (the_mesh.millisHasNowPassed(lastActive + nextSleepinSecs * 1000)) { // To check if it is time to sleep
      board.sleep(1800);             // To sleep. Wake up after 30 minutes or when receiving a LoRa packet
      lastActive = millis();
      nextSleepinSecs = 5;  // Default: To work for 5s and sleep again
    } else {
      nextSleepinSecs += 5; // When there is pending work, to work another 5s
    }
    #endif
  }
}
