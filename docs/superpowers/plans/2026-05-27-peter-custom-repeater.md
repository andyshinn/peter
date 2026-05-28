# peter Custom Repeater Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a custom MeshCore-based repeater firmware with a 6-screen button-driven OLED UI, RGB LED status indicators, and contextual long-press actions per screen. Initial targets: Ikoka Handheld and Ikoka Stick (nRF52).

**Architecture:** New PlatformIO project consumes MeshCore as a versioned library (`v1.15.0`). Upstream variant + display drivers are pulled in automatically via MeshCore's `MC_VARIANT` / `DISPLAY_CLASS` defines (no board init re-implementation). The repeater's MyMesh logic is vendored locally as `PeterMesh` to allow event hooks and behavior overrides. UI, LEDs, prefs, and hibernate are new components.

**Tech Stack:** PlatformIO, MeshCore v1.15.0, RadioLib (transitive), nRF52840 (Seeed Xiao nRF52 board package), Adafruit SSD1306 (display driver pulled by upstream variant), Unity (for native unit tests), nRF SoftDevice S140 (for hibernate).

**Spec refinement during planning:** The spec mentioned writing a custom `TieredButton`. After review, MeshCore's existing `MomentaryButton` helper already supports CLICK (= SHORT), DOUBLE_CLICK (= DOUBLE), and LONG_PRESS (= LONG) events plus an `isPressed()` query — exactly what we need after dropping `VERY_LONG`. This plan uses `MomentaryButton` directly. No design change.

**Post-implementation lessons folded back in:** Several necessary deviations from the original plan have been identified and validated. These are baked into Task 1 and Task 12 below:
1. MeshCore tag is `repeater-v1.15.0`, not `v1.15.0` (plain `v1.15.0` does not exist as a tag).
2. `[common]` needs RadioLib suppression flags + LoRa defaults to compile.
3. Variant inis must pin `platform_packages = framework-arduinoadafruitnrf52 @ 1.10700.0`.
4. `boards/seeed-xiao-afruitnrf52-nrf52840.json` must be vendored locally with `"variants_dir": "variants"` added.
5. `variants/Seeed_XIAO_nRF52840/variant.{h,cpp}` must be vendored from upstream `MeshCore/variants/ikoka_handheld_nrf/`.
6. Each variant env needs `-I .pio/libdeps/<env_name>/MeshCore/lib/ed25519`, `-I .pio/libdeps/<env_name>/MeshCore/variants/<mc_variant>`, and `lib_extra_dirs = .pio/libdeps/<env_name>/MeshCore/lib`.
7. Each variant env needs `ed25519` in `lib_deps` (linker symbols needed by Identity.cpp once PeterMesh is in play).
8. Each variant env needs `-D MAX_NEIGHBOURS=50` (peter doesn't inherit MeshCore's `nrf52_base`, so this otherwise compiles out all neighbour-tracking code).

---

## File Structure

### Production code (`src/`)

| File | Responsibility |
|---|---|
| `main.cpp` | Entry point: setup() + loop(). Mirrors simple_repeater/main.cpp lifecycle. |
| `PeterMesh.h` / `PeterMesh.cpp` | Vendored simple_repeater MyMesh, renamed. Adds event listener, EMA RSSI/SNR, repeating toggle, neighbor pruning. |
| `RateLimiter.h` | Vendored verbatim from upstream simple_repeater. |
| `PeterPrefs.h` / `PeterPrefs.cpp` | Binary-serialized prefs at `/peter_prefs` (repeating_enabled, screen_sleep_enabled, screen_sleep_secs). |
| `PeterStats.h` | Inline EMA helper (header-only, ~30 lines). |
| `IPeterEvents.h` | Listener interface (`onRx()`, `onAdvertSent()`) + `PeterEventBroadcaster` fan-out. |
| `PeterLeds.h` / `PeterLeds.cpp` | GREEN pulse on RX, BLUE heartbeat & busy indicator. Honours `LED_STATE_ON`. |
| `PeterUI.h` / `PeterUI.cpp` | 6-screen state machine, button event dispatch, screen renderers, auto-sleep. |
| `PeterHibernate.h` / `PeterHibernate.cpp` | nRF52 System OFF entry. |

### Build config

| File | Responsibility |
|---|---|
| `platformio.ini` | Root: `[common]`, `[env:native]`, `[env:ikoka_handheld_nrf]`, `[env:ikoka_stick_nrf]`. |
| `variants/ikoka_handheld_nrf/platformio.ini` | Variant-specific flags (display rotation, pin maps for LoRa, button pin). |
| `variants/ikoka_stick_nrf/platformio.ini` | Same shape, stick-specific. |
| `scripts/version.py` | Pre-script: append short git SHA to `FIRMWARE_VERSION`. |

### Tests (`test/`)

| File | Responsibility |
|---|---|
| `test/test_peter_prefs/test_peter_prefs.cpp` | Default values, round-trip serialize, version mismatch handling. |
| `test/test_peter_stats/test_peter_stats.cpp` | EMA convergence, reset behavior. |

Hardware-bound components (display rendering, LED PWM, hibernate System OFF) are validated by manual on-target acceptance, not unit tests. Build success across both target envs is itself a meaningful integration test.

---

## Task 1: Project scaffold + first MeshCore build

**Goal:** Get an empty `setup()`/`loop()` building against `MeshCore@v1.15.0` for `ikoka_handheld_nrf`. Validates that `MC_VARIANT` + `DISPLAY_CLASS` machinery pulls in upstream variant code and the SSD1306 driver, end-to-end.

**Files:**
- Create: `platformio.ini`
- Create: `variants/ikoka_handheld_nrf/platformio.ini`
- Create: `src/main.cpp`

- [ ] **Step 1: Write root `platformio.ini`**

```ini
; platformio.ini — peter custom repeater firmware
[platformio]
default_envs = ikoka_handheld_nrf
extra_configs =
    variants/ikoka_handheld_nrf/platformio.ini
    variants/ikoka_stick_nrf/platformio.ini

[common]
framework = arduino
lib_deps =
    https://github.com/meshcore-dev/MeshCore.git#v1.15.0
build_flags =
    -D FIRMWARE_VERSION='"v0.1.0"'
    -D FIRMWARE_BUILD_DATE='"27 May 2026"'
    -I src
```

- [ ] **Step 2: Write `variants/ikoka_handheld_nrf/platformio.ini`**

Copy the env section from upstream MeshCore's `variants/ikoka_handheld_nrf/platformio.ini` for the `_ssd1306_companion` variant, but replace `BUILD_EXAMPLE=companion_radio` with `MC_VARIANT=ikoka_handheld_nrf` and drop companion-radio-only include paths:

```ini
[env:ikoka_handheld_nrf]
extends = common
platform = nordicnrf52
board = seeed-xiao-afruitnrf52-nrf52840
board_build.ldscript = boards/nrf52840_s140_v7.ld
debug_tool = jlink
upload_protocol = nrfutil
build_flags =
    ${common.build_flags}
    -D NRF52_PLATFORM
    -D MC_VARIANT=ikoka_handheld_nrf
    -D IKOKA_NRF52
    -D USE_SX1262
    -D RADIO_CLASS=CustomSX1262
    -D WRAPPER_CLASS=CustomSX1262Wrapper
    -D P_LORA_TX_LED=11
    -D P_LORA_DIO_1=D1
    -D P_LORA_RESET=D2
    -D P_LORA_BUSY=D3
    -D P_LORA_NSS=D4
    -D SX126X_RXEN=D5
    -D SX126X_TXEN=RADIOLIB_NC
    -D SX126X_DIO2_AS_RF_SWITCH=1
    -D SX126X_DIO3_TCXO_VOLTAGE=1.8
    -D SX126X_CURRENT_LIMIT=140
    -D SX126X_RX_BOOSTED_GAIN=1
    -D DISPLAY_CLASS=SSD1306Display
    -D DISPLAY_ROTATION=0
    -D PIN_WIRE_SCL=D6
    -D PIN_WIRE_SDA=D7
    -D PIN_USER_BTN=D0
    -D LORA_TX_POWER=20
    -D MANUFACTURER_STRING='"peter (Ikoka Handheld E22-30dBm)"'
    -UENV_INCLUDE_GPS
lib_deps =
    ${common.lib_deps}
    adafruit/Adafruit SSD1306 @ ^2.5.13
    densaugeo/base64 @ ~1.4.0
```

- [ ] **Step 3: Write a minimal `src/main.cpp`**

```cpp
#include <Arduino.h>
#include <Mesh.h>

void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("peter v0.1.0 boot");
}

void loop() {
    delay(1000);
}
```

- [ ] **Step 4: Create the stick variant placeholder (empty file is fine for now)**

```ini
; variants/ikoka_stick_nrf/platformio.ini — placeholder, populated in Task 12
```

- [ ] **Step 5: Build**

Run: `pio run -e ikoka_handheld_nrf`
Expected: Build succeeds. Output ends with `========== [SUCCESS] ==========`. Linker may emit warnings about unused MeshCore symbols — that's fine.

- [ ] **Step 6: Commit**

```bash
git add platformio.ini variants/ src/main.cpp
git commit -m "feat: scaffold PlatformIO project, build against MeshCore v1.15.0"
```

---

## Task 2: Vendor PeterMesh + RateLimiter

**Goal:** Drop in the simple_repeater mesh logic under our own class name (`PeterMesh`), get a full repeater build (no custom UI yet — uses upstream's `NullDisplayDriver` route via `DISPLAY_CLASS`).

**Files:**
- Create: `src/PeterMesh.h` (vendor of `examples/simple_repeater/MyMesh.h`)
- Create: `src/PeterMesh.cpp` (vendor of `examples/simple_repeater/MyMesh.cpp`)
- Create: `src/RateLimiter.h` (verbatim copy)
- Modify: `src/main.cpp` (replace stub with simple_repeater main.cpp logic)

- [ ] **Step 1: Copy files from upstream**

```bash
UPSTREAM=/Users/andy/GitHub/meshcore-dev/MeshCore/examples/simple_repeater
cp "$UPSTREAM/MyMesh.h"      src/PeterMesh.h
cp "$UPSTREAM/MyMesh.cpp"    src/PeterMesh.cpp
cp "$UPSTREAM/RateLimiter.h" src/RateLimiter.h
```

- [ ] **Step 2: Rename `MyMesh` → `PeterMesh` in the vendored files**

In `src/PeterMesh.h` and `src/PeterMesh.cpp`, perform a literal text replace of `MyMesh` → `PeterMesh` (all occurrences) and update the `#include "MyMesh.h"` line in `PeterMesh.cpp` to `#include "PeterMesh.h"`.

- [ ] **Step 3: Replace `src/main.cpp` with simple_repeater's main.cpp, adapted**

Copy `examples/simple_repeater/main.cpp` from upstream and apply:
- `#include "MyMesh.h"` → `#include "PeterMesh.h"`
- `MyMesh the_mesh(...)` → `PeterMesh the_mesh(...)`
- Remove the `#ifdef DISPLAY_CLASS` block that includes `UITask.h` and the `ui_task` global — we'll replace UI in Task 7.
- Remove the `ui_task.begin(...)` and `ui_task.loop()` calls accordingly.

Verify the resulting file is ~140 lines (down from upstream's 170 since we dropped UITask wiring).

- [ ] **Step 4: Build**

Run: `pio run -e ikoka_handheld_nrf`
Expected: Build succeeds. The firmware would now boot, log "Repeater ID: ...", and act as a working MeshCore repeater over serial CLI — but no display output, since we removed the UI wiring.

If the build fails citing missing fields on `NodePrefs` (e.g. `interference_threshold`, `agc_reset_interval`, `multi_acks`), check that you copied from `simple_repeater` and not `companion_radio`. The vendored file should match upstream's `simple_repeater/MyMesh.{cpp,h}` 1:1 except for the rename.

- [ ] **Step 5: Commit**

```bash
git add src/PeterMesh.h src/PeterMesh.cpp src/RateLimiter.h src/main.cpp
git commit -m "feat: vendor simple_repeater MyMesh as PeterMesh"
```

---

## Task 3: Native test env + PeterPrefs

**Goal:** Add a `native` PIO env for host-side unit tests using Unity, and implement `PeterPrefs` test-first.

**Files:**
- Modify: `platformio.ini` (add `[env:native]`)
- Create: `test/test_peter_prefs/test_peter_prefs.cpp`
- Create: `src/PeterPrefs.h`
- Create: `src/PeterPrefs.cpp`

- [ ] **Step 1: Add native env to `platformio.ini`**

Append at the end of `platformio.ini`:

```ini
[env:native]
platform = native
test_framework = unity
build_flags =
    -std=c++17
    -I src
    -D UNIT_TEST
```

- [ ] **Step 2: Write the failing test**

Create `test/test_peter_prefs/test_peter_prefs.cpp`:

```cpp
#include <unity.h>
#include "PeterPrefs.h"
#include <cstring>

void setUp() {}
void tearDown() {}

void test_defaults_when_buffer_invalid() {
    PeterPrefs prefs;
    uint8_t empty[64] = {0};
    prefs.loadFromBuffer(empty, 0);  // empty buffer -> defaults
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
    TEST_ASSERT_GREATER_THAN(0, n);

    PeterPrefs loaded;
    loaded.loadFromBuffer(buf, n);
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
    prefs.loadFromBuffer(buf, 16);
    TEST_ASSERT_TRUE(prefs.repeating_enabled);
    TEST_ASSERT_TRUE(prefs.screen_sleep_enabled);
    TEST_ASSERT_EQUAL_UINT16(20, prefs.screen_sleep_secs);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_defaults_when_buffer_invalid);
    RUN_TEST(test_round_trip);
    RUN_TEST(test_version_mismatch_reverts_to_defaults);
    return UNITY_END();
}
```

- [ ] **Step 3: Run test to verify it fails (no implementation yet)**

Run: `pio test -e native -f test_peter_prefs`
Expected: FAIL — compilation error referencing missing `PeterPrefs.h`.

- [ ] **Step 4: Write `src/PeterPrefs.h`**

```cpp
#pragma once
#include <stdint.h>
#include <stddef.h>

#ifndef UNIT_TEST
class FS;
typedef FS FILESYSTEM;
#endif

struct PeterPrefs {
    static constexpr uint8_t CURRENT_VERSION = 1;

    bool repeating_enabled       = true;
    bool screen_sleep_enabled    = true;
    uint16_t screen_sleep_secs   = 20;

    void loadFromBuffer(const uint8_t* buf, size_t len);
    size_t saveToBuffer(uint8_t* buf, size_t cap) const;

#ifndef UNIT_TEST
    bool loadFromFile(FILESYSTEM* fs, const char* path);
    bool saveToFile(FILESYSTEM* fs, const char* path) const;
#endif
};
```

- [ ] **Step 5: Write `src/PeterPrefs.cpp`**

```cpp
#include "PeterPrefs.h"
#include <string.h>

void PeterPrefs::loadFromBuffer(const uint8_t* buf, size_t len) {
    if (len < 5 || buf[0] != CURRENT_VERSION) {
        *this = PeterPrefs{};   // revert to defaults
        return;
    }
    repeating_enabled    = buf[1] != 0;
    screen_sleep_enabled = buf[2] != 0;
    screen_sleep_secs    = (uint16_t)buf[3] | ((uint16_t)buf[4] << 8);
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
#include <FS.h>

bool PeterPrefs::loadFromFile(FILESYSTEM* fs, const char* path) {
    auto f = fs->open(path);
    if (!f) { *this = PeterPrefs{}; return false; }
    uint8_t buf[16];
    size_t n = f.read(buf, sizeof(buf));
    f.close();
    loadFromBuffer(buf, n);
    return true;
}

bool PeterPrefs::saveToFile(FILESYSTEM* fs, const char* path) const {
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
```

- [ ] **Step 6: Run tests, verify pass**

Run: `pio test -e native -f test_peter_prefs`
Expected: 3/3 PASS.

- [ ] **Step 7: Build target env to confirm file-based methods compile**

Run: `pio run -e ikoka_handheld_nrf`
Expected: SUCCESS. (PeterPrefs not yet used in main.cpp, just compiles.)

- [ ] **Step 8: Commit**

```bash
git add platformio.ini test/test_peter_prefs src/PeterPrefs.h src/PeterPrefs.cpp
git commit -m "feat: add PeterPrefs with native unit tests"
```

---

## Task 4: PeterStats EMA helper

**Goal:** Tiny inline header providing rolling-EMA tracking for RSSI/SNR. Pure logic, fully unit-testable.

**Files:**
- Create: `src/PeterStats.h`
- Create: `test/test_peter_stats/test_peter_stats.cpp`

- [ ] **Step 1: Write the failing test**

Create `test/test_peter_stats/test_peter_stats.cpp`:

```cpp
#include <unity.h>
#include "PeterStats.h"

void setUp() {}
void tearDown() {}

void test_initial_state_is_unset() {
    EmaTracker ema(0.125f);
    TEST_ASSERT_FALSE(ema.hasSample());
}

void test_first_sample_initializes() {
    EmaTracker ema(0.125f);
    ema.add(-90.0f);
    TEST_ASSERT_TRUE(ema.hasSample());
    TEST_ASSERT_EQUAL_FLOAT(-90.0f, ema.value());
}

void test_converges_toward_input() {
    EmaTracker ema(0.5f);  // aggressive alpha for fast test
    ema.add(-100.0f);
    for (int i = 0; i < 20; i++) ema.add(-80.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, -80.0f, ema.value());
}

void test_reset_clears_sample_flag() {
    EmaTracker ema(0.125f);
    ema.add(-90.0f);
    ema.reset();
    TEST_ASSERT_FALSE(ema.hasSample());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_initial_state_is_unset);
    RUN_TEST(test_first_sample_initializes);
    RUN_TEST(test_converges_toward_input);
    RUN_TEST(test_reset_clears_sample_flag);
    return UNITY_END();
}
```

- [ ] **Step 2: Run test, verify failure**

Run: `pio test -e native -f test_peter_stats`
Expected: FAIL — `PeterStats.h` not found.

- [ ] **Step 3: Write `src/PeterStats.h`**

```cpp
#pragma once

class EmaTracker {
    float _alpha;
    float _value = 0.0f;
    bool _has_sample = false;
public:
    explicit EmaTracker(float alpha) : _alpha(alpha) {}

    void add(float sample) {
        if (!_has_sample) {
            _value = sample;
            _has_sample = true;
        } else {
            _value = _value + _alpha * (sample - _value);
        }
    }

    void reset() {
        _has_sample = false;
        _value = 0.0f;
    }

    bool hasSample() const { return _has_sample; }
    float value() const { return _value; }
};
```

- [ ] **Step 4: Run tests, verify pass**

Run: `pio test -e native -f test_peter_stats`
Expected: 4/4 PASS.

- [ ] **Step 5: Commit**

```bash
git add src/PeterStats.h test/test_peter_stats
git commit -m "feat: add EmaTracker for rolling RSSI/SNR averages"
```

---

## Task 5: IPeterEvents interface + PeterMesh event hooks + EMA wiring + repeating gate

**Goal:** Extend `PeterMesh` with the public surface that UI and LEDs need: an event listener, EMA stats, a repeating toggle that gates `allowPacketForward()`, and a neighbor pruning method.

**Files:**
- Create: `src/IPeterEvents.h`
- Modify: `src/PeterMesh.h`
- Modify: `src/PeterMesh.cpp`

- [ ] **Step 1: Write `src/IPeterEvents.h`**

```cpp
#pragma once

class IPeterEvents {
public:
    virtual ~IPeterEvents() = default;
    virtual void onRx() = 0;
    virtual void onAdvertSent() = 0;
};

template <int N>
class PeterEventBroadcaster : public IPeterEvents {
    IPeterEvents* _listeners[N] = {0};
    int _count = 0;
public:
    bool add(IPeterEvents* l) {
        if (_count >= N) return false;
        _listeners[_count++] = l;
        return true;
    }
    void onRx() override {
        for (int i = 0; i < _count; i++) _listeners[i]->onRx();
    }
    void onAdvertSent() override {
        for (int i = 0; i < _count; i++) _listeners[i]->onAdvertSent();
    }
};
```

- [ ] **Step 2: Modify `src/PeterMesh.h`**

Add these `#include`s near the top:
```cpp
#include "IPeterEvents.h"
#include "PeterStats.h"
#include "PeterPrefs.h"
```

In the `class PeterMesh` body, add a public section just before the existing `public:` block (or extend that block):
```cpp
public:
    void setEventListener(IPeterEvents* listener) { _events = listener; }
    bool isRepeatingEnabled() const { return _peter_prefs.repeating_enabled; }
    void setRepeatingEnabled(bool enabled);
    void setScreenSleepEnabled(bool enabled);
    const PeterPrefs& getPeterPrefs() const { return _peter_prefs; }
    PeterPrefs& mutPeterPrefs() { return _peter_prefs; }
    float getEmaRssi() const { return _ema_rssi.value(); }
    float getEmaSnr() const { return _ema_snr.value(); }
    void resetEmaStats() { _ema_rssi.reset(); _ema_snr.reset(); }
    void pruneStaleNeighbors(uint32_t max_age_secs);
    void loadPeterPrefs();
    void savePeterPrefs();
#if MAX_NEIGHBOURS
    const NeighbourInfo* getNeighbours() const { return neighbours; }
    int getMaxNeighbours() const { return MAX_NEIGHBOURS; }
#endif
```

In the private section, add:
```cpp
    IPeterEvents* _events = nullptr;
    EmaTracker _ema_rssi{0.125f};
    EmaTracker _ema_snr{0.125f};
    PeterPrefs _peter_prefs;
```

Change `neighbours[]` access level: locate the `#if MAX_NEIGHBOURS NeighbourInfo neighbours[MAX_NEIGHBOURS];` line and ensure it's in a `protected:` section so the public getter above can return it. (If it's already `protected:`, no change needed.)

- [ ] **Step 3: Modify `src/PeterMesh.cpp` — add `#define` for prefs path**

Near the top of the file (after existing `#define`s):
```cpp
#define PETER_PREFS_FILE "/peter_prefs"
```

- [ ] **Step 4: Modify `src/PeterMesh.cpp` — hook `logRxRaw` for EMA + event**

Find `void PeterMesh::logRxRaw(float snr, float rssi, const uint8_t raw[], int len)` and at the **top** of the function body insert:
```cpp
    _ema_rssi.add(rssi);
    _ema_snr.add(snr);
    if (_events) _events->onRx();
```

- [ ] **Step 5: Modify `src/PeterMesh.cpp` — gate `allowPacketForward`**

Find `bool PeterMesh::allowPacketForward(const mesh::Packet *packet)` and at the **top** of the function body insert:
```cpp
    if (!_peter_prefs.repeating_enabled) return false;
```

- [ ] **Step 6: Modify `src/PeterMesh.cpp` — add new methods at the end of the file**

```cpp
void PeterMesh::setRepeatingEnabled(bool enabled) {
    if (_peter_prefs.repeating_enabled == enabled) return;
    _peter_prefs.repeating_enabled = enabled;
    savePeterPrefs();
}

void PeterMesh::setScreenSleepEnabled(bool enabled) {
    if (_peter_prefs.screen_sleep_enabled == enabled) return;
    _peter_prefs.screen_sleep_enabled = enabled;
    savePeterPrefs();
}

void PeterMesh::pruneStaleNeighbors(uint32_t max_age_secs) {
#if MAX_NEIGHBOURS
    uint32_t now = getRTCClock()->getCurrentTime();
    for (int i = 0; i < MAX_NEIGHBOURS; i++) {
        if (neighbours[i].advert_timestamp != 0
            && (now - neighbours[i].heard_timestamp) > max_age_secs) {
            neighbours[i].advert_timestamp = 0;
            neighbours[i].heard_timestamp = 0;
        }
    }
#endif
}

void PeterMesh::loadPeterPrefs() {
    _peter_prefs.loadFromFile(_fs, PETER_PREFS_FILE);
}

void PeterMesh::savePeterPrefs() {
    _peter_prefs.saveToFile(_fs, PETER_PREFS_FILE);
}
```

- [ ] **Step 7: Modify `src/PeterMesh.cpp` — call `loadPeterPrefs()` from `begin()`**

Find `void PeterMesh::begin(FILESYSTEM* fs)` and at the very end of the function body insert:
```cpp
    loadPeterPrefs();
```

- [ ] **Step 8: Modify `src/PeterMesh.cpp` — fire `onAdvertSent` in `sendSelfAdvertisement`**

Find `void PeterMesh::sendSelfAdvertisement(int delay_millis, bool flood)`. At the **end** of the function body insert:
```cpp
    if (_events) _events->onAdvertSent();
```

- [ ] **Step 9: Build target env**

Run: `pio run -e ikoka_handheld_nrf`
Expected: SUCCESS. If compilation complains that `_fs`, `getRTCClock()`, or `neighbours` aren't accessible, verify their declarations are `protected:` (not `private:`) on `mesh::Mesh` and `PeterMesh`.

- [ ] **Step 10: Re-run native tests to confirm we didn't break PeterPrefs**

Run: `pio test -e native`
Expected: All tests still pass.

- [ ] **Step 11: Commit**

```bash
git add src/IPeterEvents.h src/PeterMesh.h src/PeterMesh.cpp
git commit -m "feat: add event hooks, EMA stats, repeating gate to PeterMesh"
```

---

## Task 6: PeterLeds

**Goal:** GREEN pulse on RX, BLUE heartbeat when repeating, BLUE solid while button held in LONG range. Pure on-target validation.

**Files:**
- Create: `src/PeterLeds.h`
- Create: `src/PeterLeds.cpp`

- [ ] **Step 1: Write `src/PeterLeds.h`**

```cpp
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
```

- [ ] **Step 2: Write `src/PeterLeds.cpp`**

```cpp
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
#ifdef LED_BLUE
    if (LED_BLUE >= 0) {
        digitalWrite(LED_BLUE, on ? LED_STATE_ON : !LED_STATE_ON);
    }
    _blue_on = on;
#endif
}

void PeterLeds::begin() {
#ifdef LED_GREEN
    if (LED_GREEN >= 0) pinMode(LED_GREEN, OUTPUT);
#endif
#ifdef LED_BLUE
    if (LED_BLUE >= 0) pinMode(LED_BLUE, OUTPUT);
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
```

- [ ] **Step 3: Build target env**

Run: `pio run -e ikoka_handheld_nrf`
Expected: SUCCESS. Not yet wired into main.cpp — that happens in Task 7.

- [ ] **Step 4: Commit**

```bash
git add src/PeterLeds.h src/PeterLeds.cpp
git commit -m "feat: add PeterLeds (GREEN RX pulse, BLUE heartbeat)"
```

---

## Task 7: PeterUI shell — display init, boot splash, button-driven screen cycle (stub screens)

**Goal:** Stand up the UI task. Show boot splash for 4s, then cycle through 6 placeholder screens via SHORT/DOUBLE. No actions yet, no content beyond a title per screen. Auto-sleep after 20s. Wake-press is swallowed.

**Files:**
- Create: `src/PeterUI.h`
- Create: `src/PeterUI.cpp`
- Modify: `src/main.cpp` (wire UI + LEDs)

- [ ] **Step 1: Write `src/PeterUI.h`**

```cpp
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
    char _version_info[48] = {0};

    // Toast overlay
    unsigned long _toast_until = 0;
    const char* _toast_msg = nullptr;

    void wakeScreen();
    void sleepScreen();
    void renderBoot();
    void renderHome();
    void renderRadio();
    void renderStats();
    void renderNeighbors();
    void renderSleep();
    void renderPower();
    void renderToast();
    void renderStatusBar(const char* title);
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
```

- [ ] **Step 2: Write `src/PeterUI.cpp` (shell only — full screen renderers come in Task 8)**

```cpp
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

PeterUI::PeterUI(DisplayDriver& display, PeterMesh& mesh, PeterLeds& leds)
    : _display(display),
      _mesh(mesh),
      _leds(leds),
      _button(PIN_USER_BTN, LONG_PRESS_MS) {}

// NOTE on MomentaryButton polarity: the default ctor assumes active-low with
// pull-up enabled, which matches both Ikoka variants' PIN_USER_BTN=D0 wiring.
// If a future variant uses an active-high button, pass `reverse=true` here.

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
    _toast_msg = msg;
    _toast_until = millis() + duration_ms;
    _next_refresh = 0;
}

void PeterUI::onRx() {
    _next_refresh = 0;  // refresh sooner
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
            // Swallow the event produced by the wake-press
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
            if (_toast_msg && millis() < _toast_until) {
                renderToast();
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
    _display.setCursor(0, 56);
    _display.print(_toast_msg);
}

void PeterUI::dispatchLong() {
    // Stubbed here; populated in Task 10.
}

#endif // DISPLAY_CLASS
```

- [ ] **Step 3: Modify `src/main.cpp` to wire UI + LEDs**

After the existing `the_mesh` global, add:
```cpp
#include "PeterLeds.h"
#include "PeterUI.h"

static PeterLeds peter_leds;

#ifdef DISPLAY_CLASS
static PeterUI peter_ui(display, the_mesh, peter_leds);
static PeterEventBroadcaster<2> event_bus;
#else
static PeterEventBroadcaster<1> event_bus;
#endif
```

In `setup()`, after `the_mesh.begin(fs);`, add:
```cpp
    peter_leds.begin();
    peter_leds.setRepeatingEnabled(the_mesh.isRepeatingEnabled());
    event_bus.add(&peter_leds);
#ifdef DISPLAY_CLASS
    peter_ui.begin(FIRMWARE_BUILD_DATE, FIRMWARE_VERSION);
    event_bus.add(&peter_ui);
#endif
    the_mesh.setEventListener(&event_bus);
```

In `loop()`, after the existing `the_mesh.loop();` call, add:
```cpp
    peter_leds.loop();
#ifdef DISPLAY_CLASS
    peter_ui.loop();
#endif
```

- [ ] **Step 4: Build target env**

Run: `pio run -e ikoka_handheld_nrf`
Expected: SUCCESS. Firmware now compiles with full UI + LED scaffolding.

- [ ] **Step 5: Manual on-target validation**

Flash to device:
```bash
pio run -e ikoka_handheld_nrf -t upload
```

Verify:
- Boot splash shows "peter" + version + "< Repeater >" for ~4s.
- After 4s, screen transitions to a screen showing "HOME" at the top.
- Short-press cycles forward through HOME → RADIO → STATS → NEIGHBORS → SCREEN SLEEP → POWER → HOME.
- Double-press cycles backward.
- After ~20s of no presses, the OLED turns off. First press wakes it; that press does not also advance the screen.
- BLUE LED heartbeats once every 5s; RED flashes on every TX (handled by upstream); GREEN flashes when a packet arrives (verify by running a 2nd MeshCore node nearby).

- [ ] **Step 6: Commit**

```bash
git add src/PeterUI.h src/PeterUI.cpp src/main.cpp
git commit -m "feat: PeterUI shell with screen cycle, boot splash, auto-sleep"
```

---

## Task 8: Fill in screen content (HOME, RADIO, STATS)

**Goal:** Replace the title-only placeholders with the real screen content from the spec for the first three screens.

**Files:**
- Modify: `src/PeterMesh.h` (add stats accessors)
- Modify: `src/PeterMesh.cpp` (implement accessors)
- Modify: `src/PeterUI.h` (include Mesh.h for board access)
- Modify: `src/PeterUI.cpp` (replace stub renderers)

- [ ] **Step 1: Add stats accessors to PeterMesh**

In `src/PeterMesh.h`, add to the public section:
```cpp
    uint32_t getPacketsRecv() const;
    uint32_t getPacketsSent() const;
    uint16_t getTxQueueLen() const;
    uint16_t getNeighborCount() const;
    uint16_t getFloodRecv() const;
    uint16_t getFloodSent() const;
    uint16_t getDirectRecv() const;
    uint16_t getDirectSent() const;
    uint16_t getDupsFlood() const;
    uint16_t getDupsDirect() const;
    uint16_t getErrEvents() const;
    uint32_t getTotalAirTimeSecs() const;
    uint32_t getTotalUpTimeSecs() const;
    int16_t  getNoiseFloor() const;
```

In `src/PeterMesh.cpp`, append these implementations at the end:
```cpp
uint32_t PeterMesh::getPacketsRecv() const     { return getStats().n_packets_recv; }
uint32_t PeterMesh::getPacketsSent() const     { return getStats().n_packets_sent; }
uint16_t PeterMesh::getTxQueueLen() const      { return getStats().curr_tx_queue_len; }
uint16_t PeterMesh::getFloodRecv() const       { return getStats().n_recv_flood; }
uint16_t PeterMesh::getFloodSent() const       { return getStats().n_sent_flood; }
uint16_t PeterMesh::getDirectRecv() const      { return getStats().n_recv_direct; }
uint16_t PeterMesh::getDirectSent() const      { return getStats().n_sent_direct; }
uint16_t PeterMesh::getDupsFlood() const       { return getStats().n_flood_dups; }
uint16_t PeterMesh::getDupsDirect() const      { return getStats().n_direct_dups; }
uint16_t PeterMesh::getErrEvents() const       { return getStats().err_events; }
uint32_t PeterMesh::getTotalAirTimeSecs() const{ return getStats().total_air_time_secs; }
uint32_t PeterMesh::getTotalUpTimeSecs() const { return getStats().total_up_time_secs; }
int16_t  PeterMesh::getNoiseFloor() const      { return getStats().noise_floor; }

uint16_t PeterMesh::getNeighborCount() const {
#if MAX_NEIGHBOURS
    uint16_t n = 0;
    for (int i = 0; i < MAX_NEIGHBOURS; i++) {
        if (neighbours[i].advert_timestamp != 0) n++;
    }
    return n;
#else
    return 0;
#endif
}
```

Note: `getStats()` is a `mesh::Mesh` protected method that returns the `RepeaterStats` reference. If a different accessor name exists in v1.15.0, substitute it — check `MeshCore/src/Mesh.h` for the exact getter. The fields themselves (`n_packets_recv`, etc.) match `RepeaterStats` from `PeterMesh.h`.

- [ ] **Step 2: Pull board access into PeterUI for battery reading**

In `src/PeterUI.h`, add at the top of the file (with the other includes):
```cpp
#include <Mesh.h>
```

In `src/PeterUI.cpp`, replace the existing `renderStatusBar` (still a placeholder from Task 7) with:
```cpp
void PeterUI::renderStatusBar(const char* title) {
    extern mesh::MainBoard board;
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
```

- [ ] **Step 3: Replace stub `renderHome` with full implementation**

In `src/PeterUI.cpp`, replace the one-line stub `void PeterUI::renderHome() { renderStatusBar("HOME"); }` with:

```cpp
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
```

- [ ] **Step 4: Replace stub `renderRadio`**

```cpp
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
```

Note on `NodePrefs` field names: check `src/PeterMesh.h` and the upstream `helpers/CommonCLI.h` (where NodePrefs is declared in MeshCore v1.15.0). If `tx_power_dbm` is named differently (e.g. `tx_power`), substitute the actual field name.

- [ ] **Step 5: Replace stub `renderStats`**

```cpp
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
```

- [ ] **Step 6: Build + flash + verify HOME/RADIO/STATS look correct**

```bash
pio run -e ikoka_handheld_nrf -t upload
```

Cycle to each screen. Expected:
- HOME: shows node name (top-left), "REPEAT" in big text, uptime, RX/TX counts (start at 0), queue length.
- RADIO: shows frequency, SF/CR, BW/PW, RSSI/SNR (shows `--` until a packet arrives, then live EMA), noise floor.
- STATS: counters across flood/direct/dups/errors, airtime % (very small until traffic accumulates).

- [ ] **Step 7: Commit**

```bash
git add src/PeterUI.h src/PeterUI.cpp src/PeterMesh.h src/PeterMesh.cpp
git commit -m "feat: implement HOME/RADIO/STATS screen renderers"
```

---

## Task 9: Fill in NEIGHBORS, SCREEN-SLEEP, POWER screens

**Goal:** Implement the remaining three screen renderers.

**Files:**
- Modify: `src/PeterUI.cpp`

- [ ] **Step 1: Implement `renderNeighbors`**

```cpp
void PeterUI::renderNeighbors() {
    char buf[28];
    snprintf(buf, sizeof(buf), "NEIGHBORS %u", (unsigned)_mesh.getNeighborCount());
    renderStatusBar(buf);

#if MAX_NEIGHBOURS
    const NeighbourInfo* arr = _mesh.getNeighbours();
    int slot = 0;
    uint32_t now = 0;
    // Sort by recency: build a simple top-4 by heard_timestamp.
    // For simplicity at low neighbor counts, do a linear scan and pick.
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
        // Age in minutes (approx)
        uint32_t now = millis() / 1000UL;  // approx; not RTC. Good enough for display.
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
```

- [ ] **Step 2: Implement `renderSleep`**

```cpp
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
```

- [ ] **Step 3: Implement `renderPower`**

```cpp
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
```

- [ ] **Step 4: Build, flash, verify all six screens render**

```bash
pio run -e ikoka_handheld_nrf -t upload
```

Cycle and visually verify each screen matches the design.

- [ ] **Step 5: Commit**

```bash
git add src/PeterUI.cpp
git commit -m "feat: implement NEIGHBORS, SCREEN-SLEEP, POWER renderers"
```

---

## Task 10: Long-press actions per screen

**Goal:** Wire `dispatchLong()` to fire the right action on each screen. Hibernate is stubbed (just shows a toast); Task 11 finishes it.

**Files:**
- Modify: `src/PeterUI.cpp`

- [ ] **Step 1: Implement `dispatchLong()`**

```cpp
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
            showToast("Hibernate stub", 1500);
            // Task 11 replaces this with PeterHibernate::enter()
            break;
        default:
            break;
    }
}
```

- [ ] **Step 2: Build + flash**

```bash
pio run -e ikoka_handheld_nrf -t upload
```

- [ ] **Step 3: Manually verify each long-press action**

- HOME long-press → "Flood advert" toast appears; serial CLI shows advert TX.
- RADIO long-press → "Repeating OFF" toast; HOME screen now shows "PAUSED" big text. Long-press again → "Repeating ON". Reboot — value persists.
- STATS long-press → "Stats cleared" toast; counters return to 0 on next refresh.
- NEIGHBORS long-press → "Pruned >24h" toast. (Without 24h-old neighbors visible, this is a no-op but should not crash.)
- SCREEN SLEEP long-press → toggles between ENABLED/DISABLED. With DISABLED, OLED stays on past the 20s auto-off window.
- POWER long-press → "Hibernate stub" toast for now.

- [ ] **Step 4: Commit**

```bash
git add src/PeterUI.cpp
git commit -m "feat: contextual long-press actions per screen"
```

---

## Task 11: PeterHibernate + POWER screen action

**Goal:** Real deep sleep via `sd_power_system_off()` (with `NRF_POWER->SYSTEMOFF = 1` fallback). Wake only by reset button.

**Files:**
- Create: `src/PeterHibernate.h`
- Create: `src/PeterHibernate.cpp`
- Modify: `src/PeterUI.cpp` (replace stub)

- [ ] **Step 1: Write `src/PeterHibernate.h`**

```cpp
#pragma once
#include <helpers/ui/DisplayDriver.h>
#include "PeterMesh.h"
#include "PeterLeds.h"

class PeterHibernate {
public:
    static void enter(PeterMesh& mesh, PeterLeds& leds
#ifdef DISPLAY_CLASS
                     , DisplayDriver& display
#endif
    );
};
```

- [ ] **Step 2: Write `src/PeterHibernate.cpp`**

```cpp
#include "PeterHibernate.h"
#include <Arduino.h>

#ifdef NRF52_PLATFORM
extern "C" {
    #include <nrf_power.h>
    #include <nrf_sdh.h>
    uint32_t sd_power_system_off(void);
    uint8_t  sd_softdevice_is_enabled(uint8_t* p_softdevice_enabled);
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
```

- [ ] **Step 3: Update `PeterUI::dispatchLong()`**

Replace the `SCREEN_POWER` case with:
```cpp
        case SCREEN_POWER:
            PeterHibernate::enter(_mesh, _leds, _display);
            break;  // unreachable
```

At the top of `PeterUI.cpp`, add:
```cpp
#include "PeterHibernate.h"
```

- [ ] **Step 4: Build**

Run: `pio run -e ikoka_handheld_nrf`
Expected: SUCCESS. If linker errors mention `sd_power_system_off` undefined, verify that the SoftDevice s140 ldscript (`boards/nrf52840_s140_v7.ld`) is the active linker script — this comes from the upstream `MC_VARIANT` and should be active automatically.

- [ ] **Step 5: Flash and verify on-target**

```bash
pio run -e ikoka_handheld_nrf -t upload
```

- Cycle to POWER screen.
- Long-press: display shows "Hibernating…" for ~500ms, then OLED goes dark.
- The board's current draw should drop to the sub-mA range — verify with USB power meter if available, or just observe that no LEDs blink at all and the OLED stays off.
- Press the RESET button on the Xiao. The device boots fresh — splash screen appears.
- Verify persisted state: if you toggled repeating OFF before hibernating, on wake the HOME screen should show "PAUSED" still.

- [ ] **Step 6: Commit**

```bash
git add src/PeterHibernate.h src/PeterHibernate.cpp src/PeterUI.cpp
git commit -m "feat: PeterHibernate using nRF52 System OFF, wake by reset"
```

---

## Task 12: Stick variant, version injection, final acceptance

**Goal:** Add the second target variant, hook up the git-SHA-injecting pre-script, and run through the spec's full acceptance checklist on both boards.

**Files:**
- Modify: `variants/ikoka_stick_nrf/platformio.ini`
- Create: `scripts/version.py`
- Modify: `platformio.ini` (reference the pre-script)
- Modify: `src/PeterLeds.cpp` if needed (only if Stick polarity surfaces an issue)

- [ ] **Step 1: Populate `variants/ikoka_stick_nrf/platformio.ini`**

```ini
[env:ikoka_stick_nrf]
extends = common
platform = nordicnrf52
platform_packages =
    framework-arduinoadafruitnrf52 @ 1.10700.0
board = seeed-xiao-afruitnrf52-nrf52840
board_build.ldscript = boards/nrf52840_s140_v7.ld
debug_tool = jlink
upload_protocol = nrfutil
build_flags =
    ${common.build_flags}
    -D NRF52_PLATFORM
    -D MC_VARIANT=ikoka_stick_nrf
    -D XIAO_NRF52
    -D USE_SX1262
    -D RADIO_CLASS=CustomSX1262
    -D WRAPPER_CLASS=CustomSX1262Wrapper
    -D P_LORA_TX_LED=11
    -D P_LORA_DIO_1=D1
    -D P_LORA_RESET=D2
    -D P_LORA_BUSY=D3
    -D P_LORA_NSS=D4
    -D SX126X_RXEN=D5
    -D SX126X_TXEN=RADIOLIB_NC
    -D SX126X_DIO2_AS_RF_SWITCH=1
    -D SX126X_DIO3_TCXO_VOLTAGE=1.8
    -D SX126X_CURRENT_LIMIT=140
    -D SX126X_RX_BOOSTED_GAIN=1
    -D DISPLAY_CLASS=SSD1306Display
    -D DISPLAY_ROTATION=2
    -D PIN_WIRE_SCL=7
    -D PIN_WIRE_SDA=6
    -D PIN_USER_BTN=0
    -D LORA_TX_POWER=20
    -D MANUFACTURER_STRING='"peter (Ikoka Stick E22-30dBm)"'
    -D MAX_NEIGHBOURS=50
    -UENV_INCLUDE_GPS
    -I .pio/libdeps/ikoka_stick_nrf/MeshCore/lib/ed25519
    -I .pio/libdeps/ikoka_stick_nrf/MeshCore/variants/ikoka_stick_nrf
lib_deps =
    ${common.lib_deps}
    adafruit/Adafruit SSD1306 @ ^2.5.13
    densaugeo/base64 @ ~1.4.0
    ed25519
lib_extra_dirs =
    .pio/libdeps/ikoka_stick_nrf/MeshCore/lib
```

Note: this env reuses the project-level `boards/seeed-xiao-afruitnrf52-nrf52840.json` and `variants/Seeed_XIAO_nRF52840/` vendored during Task 1 — same Xiao board, same Adafruit framework variant. Only the `MC_VARIANT` define and a few pin / rotation values differ from the handheld env. The `ed25519` lib_dep entry is required (without it, the linker fails on `ed25519_create_keypair` symbols pulled in by `Identity.cpp` via `PeterMesh.cpp`).

- [ ] **Step 2: Write `scripts/version.py`**

```python
# scripts/version.py — append short git SHA to FIRMWARE_VERSION
import subprocess
Import("env")

def get_sha():
    try:
        out = subprocess.check_output(
            ["git", "rev-parse", "--short", "HEAD"],
            stderr=subprocess.DEVNULL).decode().strip()
        return out
    except Exception:
        return "dev"

sha = get_sha()
flags = env.get("BUILD_FLAGS", [])
# Replace the placeholder FIRMWARE_VERSION definition with one that includes the SHA
new_flags = []
for f in flags:
    if isinstance(f, str) and f.startswith("-D FIRMWARE_VERSION="):
        # f looks like:  -D FIRMWARE_VERSION='"v0.1.0"'
        new_flags.append(f.rstrip("'\"") + f"-{sha}" + "'\"")
    else:
        new_flags.append(f)
# Cleaner approach: just append an additional FIRMWARE_VERSION that wins via -D order
env.Append(BUILD_FLAGS=[f'-D FIRMWARE_GIT_SHA=\\"{sha}\\"'])
```

Note: macro `FIRMWARE_GIT_SHA` is appended; we'll display it on the boot screen alongside `FIRMWARE_VERSION`.

- [ ] **Step 3: Hook the pre-script into `[common]` in `platformio.ini`**

Add this line under `[common]`:
```ini
extra_scripts = pre:scripts/version.py
```

- [ ] **Step 4: Update boot splash to show SHA when defined**

In `src/PeterUI.cpp` `renderBoot()`, replace the version-info line with:
```cpp
    char vbuf[64];
#ifdef FIRMWARE_GIT_SHA
    snprintf(vbuf, sizeof(vbuf), "%s-%s", _version_info, FIRMWARE_GIT_SHA);
#else
    snprintf(vbuf, sizeof(vbuf), "%s", _version_info);
#endif
    w = _display.getTextWidth(vbuf);
    _display.setCursor((_display.width() - w) / 2, 30);
    _display.print(vbuf);
```

- [ ] **Step 5: Build both envs**

Run:
```bash
pio run -e ikoka_handheld_nrf
pio run -e ikoka_stick_nrf
```
Expected: Both succeed. Boot splash now shows `v0.1.0-<sha7> (27 May 2026)`.

- [ ] **Step 6: Flash + run the full acceptance checklist from the spec**

For each board (handheld, stick):

1. ✅ Build from clean checkout (`pio run -e <env>` succeeds).
2. ✅ Boot splash shows "peter" + version-with-sha + "< Repeater >" for ~4s, then transitions to HOME.
3. ✅ Forward cycle (short-press) and backward cycle (double-press) work through all 6 screens.
4. ✅ Long-press on each screen performs the listed action.
5. ✅ Toggle repeating OFF, reboot, return to HOME → still shows "PAUSED".
6. ✅ GREEN flashes on RX (use a second MeshCore node to inject traffic).
7. ✅ RED flashes on every TX (verify by sending a flood-advert from HOME long-press).
8. ✅ BLUE heartbeats every ~5s while repeating is ON; goes dark when paused.
9. ✅ USB serial CLI: connect via `pio device monitor`, issue `nodes`, `stats`, `set name foo` — all respond as upstream simple_repeater would.
10. ✅ Hibernate from POWER screen: "Hibernating…" → dark → reset wakes back up; prefs persisted.

- [ ] **Step 7: Commit**

```bash
git add variants/ikoka_stick_nrf scripts/version.py platformio.ini src/PeterUI.cpp
git commit -m "feat: stick variant, git-sha version injection, acceptance complete"
```

---

## Notes / known follow-ups (out of scope for this plan)

- **STATS-2 screen** — additional ratios beyond what fits in STATS. Reserved for a future plan.
- **GPS toggle** — will be added as a new SCREEN_GPS conditional on `#ifdef ENV_INCLUDE_GPS` when a GPS-capable variant lands.
- **Field-name verification.** Several `NodePrefs` field references (`tx_power_dbm`, etc.) assume MeshCore v1.15.0's struct shape. If a build fails with "no member named X", check the actual field name in `MeshCore/src/helpers/CommonCLI.h` and substitute.
- **`getStats()` accessor name on `mesh::Mesh`.** The plan assumes a `getStats()` getter that returns `RepeaterStats&`. If the actual MeshCore method has a different name or is a member field name, adapt the accessors in Task 8 Step 3.
- **`MAX_NEIGHBOURS` define.** Default is 0 in MeshCore unless set; for our use we may want to force-define it (e.g. `-D MAX_NEIGHBOURS=16`) in both variant inis if not already inherited. Verify the value during Task 9 testing and add the define if neighbors don't appear.
