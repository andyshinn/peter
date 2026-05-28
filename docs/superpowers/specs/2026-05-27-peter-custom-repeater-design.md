# peter — custom MeshCore repeater firmware

**Date:** 2026-05-27
**Status:** Design accepted, ready for planning
**Project root:** `/Users/andy/GitHub/andyshinn/peter`

## Overview

A custom PlatformIO firmware that builds on top of MeshCore (consumed as a versioned library at `v1.15.0`). It behaves as a standard MeshCore repeater on the air, but adds a button-driven OLED UI with contextual actions on each screen and an RGB LED status scheme.

Initial target hardware: Ikoka Nano Handheld (nRF52) and Ikoka Stick (nRF52). Project layout mirrors upstream MeshCore's `variants/` pattern so we can grow to additional boards later.

## Goals

- A drop-in MeshCore repeater (FIRMWARE_ROLE stays `"repeater"`, so the mesh treats it as a standard repeater node).
- Useful at-a-glance information on the device's own screen — current radio params, packet stats, neighbors, status.
- Operate the repeater (advert, pause repeating, clear stats, hibernate) from the device itself without USB.
- Visual feedback via the RGB LED: a glance tells you whether packets are flowing and whether the repeater is active.
- One firmware image per board variant, configurable via the existing MeshCore CLI over USB serial.

## Non-goals (v1)

- BLE configuration / SerialBLEInterface.
- GPS toggle UI (will appear conditionally on future variants that define `ENV_INCLUDE_GPS=1`; not enabled on either initial board).
- STATS-2 screen with extended ratios (deferred to v2).
- Factory reset and software reboot from the UI.
- ESP-NOW / RS232 mesh bridges.

## How MeshCore is consumed

MeshCore is added as a versioned PlatformIO library dependency:

```ini
lib_deps = https://github.com/meshcore-dev/MeshCore.git#repeater-v1.15.0
```

MeshCore's `library.json` runs `build_as_lib.py`, which interprets several CPP defines to compose the source filter:

- `-D MC_VARIANT=ikoka_handheld_nrf` — pulls upstream variant source from `variants/ikoka_handheld_nrf/` (board init, target.cpp, variant.cpp). We do **not** re-implement variant board code.
- `-D NRF52_PLATFORM` and `-D DISPLAY_CLASS=SSD1306Display` — pulls platform helpers and display driver from MeshCore.

We deliberately do **not** use `BUILD_EXAMPLE=simple_repeater`. Instead, we vendor `simple_repeater/MyMesh.{cpp,h}` and `RateLimiter.h` into our `src/` directory as `PeterMesh.{cpp,h}` and `RateLimiter.h`. This lets us hook the mesh callbacks (`logRxRaw`, `logTx`, `allowPacketForward`) without forking upstream.

`P_LORA_TX_LED=LED_RED` is already wired by both Ikoka variants — RED automatically flashes on every transmit. Our LED controller does not touch RED.

## Project layout

```
peter/
├── platformio.ini                          # root: common build flags, env list
├── platformio.local.ini.example            # optional local override template
├── scripts/
│   └── version.py                          # injects git SHA into FIRMWARE_VERSION
├── src/
│   ├── main.cpp                            # mirrors simple_repeater/main.cpp lifecycle
│   ├── PeterMesh.{h,cpp}                   # vendored MyMesh, renamed, with new hooks
│   ├── PeterUI.{h,cpp}                     # 6-screen state machine + screen renderers
│   ├── PeterLeds.{h,cpp}                   # GREEN pulse on RX, BLUE heartbeat / busy
│   ├── TieredButton.{h,cpp}                # SHORT / DOUBLE / LONG event classifier
│   ├── PeterHibernate.{h,cpp}              # nRF52 System OFF deep-sleep helper
│   ├── PeterPrefs.{h,cpp}                  # binary prefs file at /peter_prefs
│   ├── PeterStats.h                        # rolling-EMA helper for RSSI/SNR
│   ├── RateLimiter.h                       # vendored verbatim from simple_repeater
│   └── IPeterEvents.h                      # callback interface: onRx, onTx, onAdvertSent
├── variants/
│   ├── ikoka_handheld_nrf/platformio.ini   # extends upstream via MC_VARIANT
│   └── ikoka_stick_nrf/platformio.ini      # extends upstream via MC_VARIANT
└── docs/superpowers/specs/
    └── 2026-05-27-peter-custom-repeater-design.md
```

`variants/<board>/platformio.ini` in this project only contains *firmware-level* configuration (env name, display rotation if needed, polarity flags). Board-level details (pin maps, board init, target.cpp) come from upstream via `MC_VARIANT`.

## Components

### PeterMesh (extends `mesh::Mesh`, implements `CommonCLICallbacks`)

Subclass of MeshCore's `Mesh` mirroring the simple_repeater example. Renamed from `MyMesh` so it's clear this is our customized version. Additions over upstream:

- `float ema_rssi, ema_snr` — exponential moving averages updated in `logRxRaw()` with α≈0.125 (~16-packet window).
- `void setEventListener(IPeterEvents* listener)` — fires `onRx()` after every received frame and `onAdvertSent()` after self-advertisements. (TX events are visualized by upstream's `P_LORA_TX_LED`, so we don't need a separate callback for that.)
- `bool isRepeatingEnabled() const` / `void setRepeatingEnabled(bool)` — reads/writes `peter_prefs.repeating_enabled`. The setter calls `PeterPrefs::save()`.
- `bool allowPacketForward(const mesh::Packet*) override` — first checks `peter_prefs.repeating_enabled`; returns false if disabled. Otherwise defers to the upstream simple_repeater logic.
- `void pruneStaleNeighbors(uint32_t max_age_secs)` — iterates `neighbours[]` and zeros entries older than the threshold. Exposed because we need it from PeterUI (NEIGHBORS long-press); the upstream `neighbours[]` array is currently a private member of MyMesh, so the public method provides the access path.
- Holds a `PeterPrefs` instance which loads/saves to `/peter_prefs` on InternalFS.

### PeterUI

State machine and renderer for the six screens plus boot splash. Owns:

- `current_screen` (0–5)
- `boot_until_ms`, `auto_off_at_ms`, `next_refresh_at_ms`
- `TieredButton button`
- `bool screen_on`
- A pointer/reference to `PeterMesh` (for stats reads, action callbacks)

Implements `IPeterEvents`:
- `onRx()` — schedules a refresh sooner if a stats-bearing screen is visible.
- `onAdvertSent()` — briefly shows "Advert sent" toast overlay on HOME screen.

Per-screen renderers are simple `void renderHome(DisplayDriver&)` etc. methods. Refresh rate: 1 Hz baseline, bumped to ~5 Hz for the first 500ms after any event.

**Button handling logic:**
- When `TieredButton::poll()` emits an event:
  - If the display was off at the start of the press that produced this event, swallow the event entirely (just wake the display and reset the auto-off timer). This applies to all of `SHORT`, `DOUBLE`, `LONG` while waking.
  - Otherwise:
    - `SHORT` → `current_screen = (current_screen + 1) % 6`
    - `DOUBLE` → `current_screen = (current_screen + 5) % 6`
    - `LONG` → dispatch to per-screen action handler
- `TieredButton::isHeld()` is queried separately by `PeterLeds` to drive the solid BLUE during LONG-range hold.

### PeterLeds

Implements `IPeterEvents`. Internally schedules off-times per LED.

- `onRx()` → set GREEN on, schedule off in 80ms.
- `loop()` → on each tick: if `peter_prefs.repeating_enabled`, toggle BLUE every 5000ms (single short blink ≈ 80ms). If a button is held in `LONG`-range, keep BLUE solid until release (visual confirmation).
- Respects `LED_STATE_ON` from the variant header for active-high vs active-low wiring.
- Does not touch RED (auto-wired upstream via `P_LORA_TX_LED`).

### TieredButton

Polls `PIN_USER_BTN` every ~30ms. Tracks press-down timestamp. On release, classifies elapsed:
- `< 800ms` → buffer as candidate `SHORT` for up to 250ms; promote to `DOUBLE` if a second press starts within the window. Otherwise emit `SHORT`.
- `≥ 800ms` → emit `LONG` (on release, not at threshold).

API:
```cpp
enum class ButtonEvent { NONE, SHORT, DOUBLE, LONG };
class TieredButton {
public:
  TieredButton(int pin, bool active_low = true);
  void begin();
  ButtonEvent poll();           // call from main loop; returns one event per cycle
  bool isHeld() const;          // true while pressed (for LED feedback)
  uint32_t pressDurationMs() const;
};
```

### PeterHibernate

Single function `void enter()`:
1. Save `PeterPrefs` and call `the_mesh.savePrefs()`.
2. Render a "Hibernating…" overlay on the display for 500ms.
3. Turn display off, set all our LEDs off (RED can't be controlled here since it's pin-wired to TX).
4. Put radio to sleep: `radio_driver.sleep()` (RadioLib API).
5. Call `sd_power_system_off()` if SoftDevice is enabled, otherwise write `NRF_POWER->SYSTEMOFF = 1`.

Wake-up is reset only — there is no GPIO wake configured. All RAM is lost on hibernate (this is fine because prefs and identity are persisted to flash).

### PeterPrefs

Tiny binary struct stored at `/peter_prefs` in InternalFS:

```cpp
struct PeterPrefsData {
  uint8_t version;             // currently 1; rejected on mismatch (reverts to defaults)
  bool repeating_enabled;      // default true
  bool screen_sleep_enabled;   // default true
  uint16_t screen_sleep_secs;  // default 20
};
```

Methods `load()` and `save()` use `FILESYSTEM*` from main.cpp. Defaults applied when file is missing or version mismatch.

### IPeterEvents

```cpp
class IPeterEvents {
public:
  virtual void onRx() = 0;
  virtual void onAdvertSent() = 0;
};
```

Both `PeterUI` and `PeterLeds` implement it. `PeterMesh::setEventListener()` accepts a single pointer; we wrap with a small fan-out class `EventBroadcaster : public IPeterEvents` that forwards to N listeners.

## Screens

All screens render to the SSD1306 128×64 OLED at 1 Hz baseline.

### Screen 0 — HOME
```
peter-01                                87% ◐
REPEAT
UP        2d 14h
RX/TX     1842 / 1810
QUEUE     0
```
- Big-text status: "REPEAT" when `repeating_enabled`, "PAUSED" otherwise.
- Battery is read via `board.getBattMilliVolts()` (already provided by upstream variant).
- **Long-press:** send flood-mode self-advertisement.

### Screen 1 — RADIO
```
RADIO                                   87% ◐
FREQ      915.000
SF/CR     11 / 5
BW/PW     250 / 22dBm
RSSI/SNR  -94 / +5.8
NOISE     -110 dBm
```
- RSSI / SNR are 16-sample EMAs (NOT last-packet).
- **Long-press:** toggle `repeating_enabled` and save prefs.

### Screen 2 — STATS
```
STATS                                   87% ◐
FLOOD R/S    1402 / 1390
DIRECT R/S    440 / 420
DUPS f/d       33 / 5
ERR/FULL        2 / 0
AIRTIME        1.7 %
```
- AIRTIME = `total_air_time_secs / total_up_time_secs * 100`. Shown as percentage, not seconds.
- **Long-press:** `the_mesh.clearStats()` and reset our EMA state.

### Screen 3 — NEIGHBORS
```
NEIGHBORS · 4                           87% ◐
a4f2                       +5.2 · 12m
8b91                       +3.1 · 28m
3d6e                       -1.4 · 1h
7012                       -4.0 · 3h
```
- Top 4 neighbors by recency from `PeterMesh::neighbours[]`.
- Header shows total count.
- **Long-press:** prune entries with `heard_timestamp` older than 24h.

### Screen 4 — SCREEN SLEEP
```
SCREEN SLEEP                            87% ◐
ENABLED
Auto-off after        20 s
Mode                  display off
```
- Big-text state: "ENABLED" or "DISABLED".
- **Long-press:** toggle `screen_sleep_enabled` and save prefs.

### Screen 5 — POWER
```
POWER                                   87% ◐
HIBERNATE?
Long-press to confirm
Wake by reset button
```
- **Long-press:** call `PeterHibernate::enter()`.

### Boot splash (one-shot, ~4 s)
```
              peter
        v0.1.0 (27 May 2026)
            < Repeater >
```

## Button gestures (summary)

| Display state | Event | Action |
|---|---|---|
| Off | any press | wake display, do not advance |
| On | SHORT | next screen |
| On | DOUBLE | previous screen |
| On | LONG | per-screen action (table above) |

`LONG` threshold: 800ms. `DOUBLE` window: 250ms between releases.

## LED scheme

| LED | Pin | Behaviour | Owned by |
|---|---|---|---|
| RED | 11 | Flashes on every TX | MeshCore (`P_LORA_TX_LED`) |
| GREEN | 13 | ~80ms pulse on every RX frame | PeterLeds |
| BLUE | 12 | 5s heartbeat blink when repeating enabled; solid while button held in LONG range | PeterLeds |

Polarity from variant `LED_STATE_ON` (handheld = 1, stick = 0).

## Persistence

Two separate prefs stores; neither knows about the other.

- **NodePrefs** (existing, owned by MeshCore) — radio params, node name, advertising intervals. Unchanged. Lives at the path MeshCore already manages.
- **PeterPrefs** (new) — `repeating_enabled`, `screen_sleep_enabled`, `screen_sleep_secs`. Lives at `/peter_prefs` in InternalFS. Loaded once at boot; saved synchronously on each toggle.

Identity (`self_id`) still uses MeshCore's IdentityStore at its standard path.

## Build configuration

### Root `platformio.ini` (sketch)

```ini
[platformio]
default_envs =

[common]
build_flags =
  -D FIRMWARE_VERSION='"v0.1.0"'
  -D FIRMWARE_BUILD_DATE='"27 May 2026"'
  -I src
lib_deps =
  https://github.com/meshcore-dev/MeshCore.git#repeater-v1.15.0

[env:ikoka_handheld_nrf]
extends = common
; ... includes variants/ikoka_handheld_nrf/platformio.ini fragment

[env:ikoka_stick_nrf]
extends = common
; ... includes variants/ikoka_stick_nrf/platformio.ini fragment
```

### Variant fragments

Each `variants/<board>/platformio.ini` defines the env-specific flags. Example structure for handheld:

```ini
[env:ikoka_handheld_nrf]
platform = nordicnrf52
board = seeed-xiao-afruitnrf52-nrf52840
build_flags =
  ${common.build_flags}
  -D MC_VARIANT=ikoka_handheld_nrf
  -D NRF52_PLATFORM
  -D DISPLAY_CLASS=SSD1306Display
  -D DISPLAY_ROTATION=0
  -D USE_SX1262
  -D RADIO_CLASS=CustomSX1262
  -D WRAPPER_CLASS=CustomSX1262Wrapper
  -D PIN_USER_BTN=D0
  -D PIN_WIRE_SCL=D6
  -D PIN_WIRE_SDA=D7
  -D LORA_TX_POWER=20
  ; ... LoRa pin map, SX126X flags
```

The exact pin map is copied from MeshCore's `variants/ikoka_handheld_nrf/platformio.ini`. The stick fragment is similar but with `DISPLAY_ROTATION=2` and different SCL/SDA pins.

### `scripts/version.py` (PIO pre-script)

Reads `git rev-parse --short HEAD` and appends to `FIRMWARE_VERSION` as `v0.1.0-abc1234`. If `git` is missing or the repo is dirty, falls back to `v0.1.0-dev`.

## Implementation notes / risks

- **`neighbours[]` is private on upstream MyMesh.** Since we're vendoring (renaming to `PeterMesh`), we can simply make it `protected:` or expose a public iterator.
- **`sd_power_system_off()` requires SoftDevice running.** If we ever build a no-BLE variant where SoftDevice isn't enabled, the fallback path (`NRF_POWER->SYSTEMOFF = 1`) handles that.
- **`DOUBLE`-press latency.** The 250ms detection window means every forward cycle has a quarter-second delay. If the feel is sluggish during integration testing, we can drop the window to 180ms.
- **`P_LORA_TX_LED` and our LED helper.** Since pin 11 is configured as an output by both MeshCore's variant init and our `PeterLeds::begin()`, we must avoid initializing pin 11 in our LED helper at all — confirm in code review that we never touch pin 11.
- **Vendored MyMesh upgrades.** When bumping MeshCore beyond v1.15.0, the simple_repeater MyMesh source upstream may change. Migration plan: diff our vendored `PeterMesh.{cpp,h}` against the new upstream `MyMesh` and merge by hand. Document the upstream commit pinned to.
- **Stats counter overflow.** Several `RepeaterStats` fields are `uint32_t`; airtime in seconds will roll over at ~136 years so it's fine, but `n_packets_recv` could roll over in extreme deployments — we accept this for v1.

## Acceptance criteria

- Builds `env:ikoka_handheld_nrf` and `env:ikoka_stick_nrf` from a clean checkout with `pio run`.
- Flashed firmware boots, shows splash for ~4s, transitions to HOME screen.
- Button cycle forward / backward works through all 6 screens; LONG on each screen performs the action listed in the screen table.
- Repeating toggle persists across reboot (toggle off, reboot, returns to HOME with "PAUSED" big text).
- GREEN LED pulses visibly on received packets; RED already pulses on TX; BLUE heartbeats every 5s when repeating is enabled.
- USB serial CLI still functions (MeshCore's CommonCLI commands accepted).
- Hibernate: from POWER screen, long-press triggers display showing "Hibernating…", device draws ≈deep-sleep current, only reset button restarts.

## Out of scope, parking lot

Tracked here so we don't forget but explicitly *not* part of v1:

- STATS-2 screen with extended ratios (e.g., dup ratio %, error rate %, RX→TX efficiency %).
- GPS toggle screen (conditional on future `ENV_INCLUDE_GPS` variant).
- BLE config via SerialBLEInterface.
- Software-triggered reboot from UI.
- Factory reset gesture (would need a double-confirm).
- Additional variants (ikoka_nano_nrf without screen, heltec_t114, etc.).
