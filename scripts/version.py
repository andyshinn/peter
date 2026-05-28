# scripts/version.py — append short git SHA to firmware build
import subprocess
Import("env")

def get_sha():
    try:
        return subprocess.check_output(
            ["git", "rev-parse", "--short", "HEAD"],
            stderr=subprocess.DEVNULL).decode().strip()
    except Exception:
        return "dev"

sha = get_sha()
env.Append(BUILD_FLAGS=[f'-D FIRMWARE_GIT_SHA=\\"{sha}\\"'])
