# Pre-script: patch MeshCore's downloaded variant.h to match our hardware.
#
# Two upstream defaults are wrong for the actual Xiao nRF52840 wiring used in
# both Ikoka Handheld and Ikoka Stick units we target:
#
#   - LED_STATE_ON  : upstream is (1), correct is (0). The on-board RGB LED is
#                     common-anode (LOW = lit).
#   - LED_BLUE      : upstream is (12), we want (-1) so the BSP's Bluefruit
#                     `bluefruit_blinky_cb` no-ops its DFU LED toggle (the
#                     callback does `digitalToggle(LED_BLUE)`, and our PeterLeds
#                     uses PETER_LED_BLUE for the same pin without interference).
#
# Patching upstream's variant.h is necessary because:
#   1. Both our project's `variants/Seeed_XIAO_nRF52840/variant.h` and
#      upstream MeshCore's `variants/ikoka_handheld_nrf/variant.h` carry the
#      same header guard, so whichever is found first on the include path wins.
#   2. We need upstream's path on -I anyway so MeshCore's IkokaNrf52Board.cpp /
#      target.cpp can find their local headers.
#
# Runs every build. Idempotent — only writes when a change is needed.

import re
import sys
from pathlib import Path

Import("env")  # type: ignore

VARIANT_NAME_FLAG = "MC_VARIANT"
LIB_BASE = Path(env.subst("$PROJECT_DIR")) / ".pio" / "libdeps" / env.subst("$PIOENV") / "MeshCore" / "variants"

# Discover which MC_VARIANT this env is using by walking the build_flags
mc_variant = None
for f in env.get("BUILD_FLAGS", []):
    if isinstance(f, str) and f.startswith("-D MC_VARIANT="):
        mc_variant = f.split("=", 1)[1].strip()
        break
    if isinstance(f, tuple) and f[0] == "MC_VARIANT":
        mc_variant = str(f[1]).strip()
        break

if mc_variant is None:
    print("[patch_meshcore_variant] MC_VARIANT not set; skipping")
    sys.exit(0)

variant_h = LIB_BASE / mc_variant / "variant.h"
if not variant_h.exists():
    # MeshCore lib not yet downloaded — PIO runs this script even before lib_deps
    # are resolved on first build. The post-resolve build will patch then.
    print(f"[patch_meshcore_variant] {variant_h} not present yet; will retry next build")
    sys.exit(0)

src = variant_h.read_text()
orig = src

src = re.sub(
    r"#define\s+LED_STATE_ON\s+\(1\)[^\n]*",
    "#define LED_STATE_ON            (0)     // peter: patched — Xiao RGB is common-anode (LOW = lit)",
    src,
)
src = re.sub(
    r"#define\s+LED_BLUE\s+\(12\)[^\n]*",
    "#define LED_BLUE                (-1)    // peter: patched — neutralize Bluefruit DFU LED toggle\n#define PETER_LED_BLUE          (12)    // peter: actual pin for our heartbeat",
    src,
)

if src != orig:
    variant_h.write_text(src)
    print(f"[patch_meshcore_variant] patched {variant_h}")
else:
    # Likely already patched on a previous build
    print(f"[patch_meshcore_variant] {variant_h} already patched (or no match)")
