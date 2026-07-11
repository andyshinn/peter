# Pre-script: make upstream MeshCore's simple_repeater MyMesh usable as the
# base class for PeterMesh.
#
# MyMesh lives under examples/ in the MeshCore dependency, which PlatformIO does
# not put on the include path or compile by default. This script:
#   1. Adds examples/simple_repeater to CPPPATH so <MyMesh.h> (and its local
#      "RateLimiter.h") resolve, and so src/vendor_mymesh.cpp can #include
#      <MyMesh.cpp>.
#   2. Promotes MyMesh's leading (private) member block to protected, so the
#      PeterMesh subclass can read neighbours[], uptime_millis and _fs.
#
# Idempotent; safe to run every build. Mirrors patch_meshcore_variant.py.

import sys
from pathlib import Path

Import("env")  # type: ignore

EX_DIR = (Path(env.subst("$PROJECT_DIR")) / ".pio" / "libdeps"
          / env.subst("$PIOENV") / "MeshCore" / "examples" / "simple_repeater")

# 1. Include path — needed at compile time regardless of patch state.
env.Append(CPPPATH=[str(EX_DIR)])

# 2. Protected-access patch.
mymesh_h = EX_DIR / "MyMesh.h"
if not mymesh_h.exists():
    # Deps not resolved yet on a cold build; the post-resolve build will patch.
    print(f"[patch_meshcore_mymesh] {mymesh_h} not present yet; will retry next build")
    sys.exit(0)

MARKER = "// peter: expose base state to PeterMesh subclass"
src = mymesh_h.read_text()

if MARKER in src:
    print("[patch_meshcore_mymesh] already patched")
else:
    anchor = "class MyMesh : public mesh::Mesh, public CommonCLICallbacks {"
    if anchor not in src:
        print("[patch_meshcore_mymesh] ERROR: MyMesh class anchor not found; "
              "upstream may have changed the class declaration")
        sys.exit(1)
    src = src.replace(anchor, anchor + "\nprotected:  " + MARKER, 1)
    mymesh_h.write_text(src)
    print(f"[patch_meshcore_mymesh] patched {mymesh_h}")
