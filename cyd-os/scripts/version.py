Import("env")  # noqa: F821  (SCons/PlatformIO)
import subprocess


def sh(cmd):
    try:
        return subprocess.check_output(cmd, stderr=subprocess.DEVNULL).decode().strip()
    except Exception:
        return ""


ver = sh(["git", "describe", "--tags", "--always"]) or "dev"
env.Append(CPPDEFINES=[("FW_BUILD", env.StringifyMacro(ver))])  # noqa: F821
print("CYD-OS build id:", ver)
