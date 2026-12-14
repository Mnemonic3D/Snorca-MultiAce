#!/usr/bin/env python3
"""Reject Claude editor/session files in repository and application packages."""
import argparse
from pathlib import Path
import re
import subprocess
import zipfile


MARKER = re.compile(r"^\.?claude(?:[._-]|$)", re.IGNORECASE)


def rejected(paths):
    return sorted({path for path in paths if any(MARKER.match(part) for part in path.replace("\\", "/").split("/"))})


def members(path):
    if path.is_dir():
        return (p.relative_to(path).as_posix() for p in path.rglob("*"))
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as pack:
            return pack.namelist()
    if path.suffix.lower() == ".exe":
        result = subprocess.check_output(["7z", "l", "-slt", str(path.resolve())], text=True, encoding="utf-8", errors="replace")
        header, divider, entries = result.partition("\n----------\n")
        if not divider or "Type = Nsis" not in header:
            raise ValueError(f"{path}: not a readable NSIS installer")
        paths = [line.removeprefix("Path = ") for line in entries.splitlines() if line.startswith("Path = ")]
        if not paths:
            raise ValueError(f"{path}: empty NSIS listing")
        return paths
    raise ValueError(f"{path}: unsupported package type; pass an extracted directory")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--tracked", action="store_true", help="include the current Git index")
    p.add_argument("payloads", nargs="*", type=Path)
    a = p.parse_args()
    if not a.tracked and not a.payloads:
        p.error("specify --tracked or one or more payloads")
    targets = []
    if a.tracked:
        paths = subprocess.check_output(["git", "ls-files", "-z"]).decode("utf-8", errors="surrogateescape").split("\0")
        targets.append(("Git index", paths))
    targets.extend((str(path), members(path)) for path in a.payloads)
    failed = False
    for label, paths in targets:
        bad = rejected(paths)
        if bad:
            failed = True
            print(f"FAIL {label}: Claude files or folders: {', '.join(bad)}")
        else:
            print(f"PASS {label}: no Claude files or folders")
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
