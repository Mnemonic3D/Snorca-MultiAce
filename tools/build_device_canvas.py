#!/usr/bin/env python3
"""Build the local, self-contained device page from the reviewed canvas parts."""
import argparse
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1] / "resources/web/device_canvas"
PARTS = ("state.js", "live-app-head.part", "diagram-ace.part", "live-routes.part",
         "diagram-printer.part", "live-app-tail.part", "monitoring.part")
def assemble():
    shell = (ROOT / "shell.html").read_bytes().decode("utf-8")
    marker = "/* APP_SCRIPT */"
    if shell.count(marker) != 1:
        raise ValueError("Expected exactly one local script marker")
    script = "\n".join((ROOT / name).read_bytes().decode("utf-8") for name in PARTS)
    if "</script" in script.lower():
        raise ValueError("Unsafe embedded script terminator")
    return shell.replace(marker, script)
def main():
    cli = argparse.ArgumentParser()
    cli.add_argument("--check", action="store_true")
    args = cli.parse_args()
    data = assemble().encode("utf-8")
    target = ROOT / "index.html"
    if args.check:
        if target.read_bytes() != data:
            raise SystemExit("Device Canvas generated page differs from source")
        print("Device Canvas generated page matches reviewed parts")
    else:
        target.write_bytes(data)
if __name__ == "__main__":
    main()
