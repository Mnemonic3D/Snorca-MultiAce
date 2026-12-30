#!/usr/bin/env python3
"""Verify the exact RC2 original and reviewed updated AppImage, then generate BSDIFF40."""
from pathlib import Path
import hashlib
import sys
import bsdiff4

old, new, out = map(Path, sys.argv[1:])
assert hashlib.sha256(old.read_bytes()).hexdigest() == "1ed511c6f917a67fb3e7c3ab400b491c9016730c2770d027e2a985939b353ba4"
assert hashlib.sha256(new.read_bytes()).hexdigest() == "e71e9a5b1f7ea832a2be6f190a2374ba3b4fa0b79c137fcca662187a67a14bc9"
bsdiff4.file_diff(str(old),str(new),str(out))
assert bsdiff4.patch(old.read_bytes(),out.read_bytes()) == new.read_bytes()
print("Verified delta:",hashlib.sha256(out.read_bytes()).hexdigest())
