#!/usr/bin/env python3
"""Prepare the pinned offline Munch runtime for the Windows install tree."""
import argparse
import hashlib
import io
from pathlib import Path
import shutil
import tempfile
from urllib.request import urlopen
from zipfile import ZipFile, ZIP_DEFLATED, ZipInfo

ROOT = Path(__file__).resolve().parents[2]
RESOURCES = ROOT / "resources" / "muncher"
CODE = ROOT / "src" / "muncher"
PYTHON = ("python.zip", "https://www.python.org/ftp/python/3.14.11/python-3.14.11-embed-amd64.zip",
          "52b9775fe08eb7344068fb2ea161482cd78fdccbbe921603271cd60aaaec5964")
PILLOW = ("pillow.whl", "https://files.pythonhosted.org/packages/50/e2/7ad17747517e4c813dca78257d6bb593466f8231baf1384bc98d92745edb/pillow-13.0.0-cp314-cp314-win_amd64.whl",
          "f7cbb7a64e7ec664775195e4f81923bc8a93d9451b963f844e59118f63147a7a")
# No installer, package manager, remote debugger or networking modules are used by this converter.
RUNTIME = ("python.exe", "python314.dll", "python3.dll", "python314.zip", "python314._pth",
           "vcruntime140.dll", "vcruntime140_1.dll", "_elementtree.pyd", "pyexpat.pyd", "unicodedata.pyd",
           "_bz2.pyd", "_lzma.pyd", "_zstd.pyd", "LICENSE.txt")


def checked_archive(spec, cache):
    filename, url, digest = spec
    path = cache / filename
    if path.exists():
        payload = path.read_bytes()
    else:
        with urlopen(url, timeout=60) as response:
            payload = response.read(32 * 1024 * 1024 + 1)
        if len(payload) > 32 * 1024 * 1024:
            raise ValueError("Unexpected Munch runtime archive size")
    if hashlib.sha256(payload).hexdigest() != digest:
        raise ValueError(f"{filename}: unexpected SHA-256")
    if not path.exists():
        path.write_bytes(payload)
    return ZipFile(io.BytesIO(payload))


def member(pack, filename, content):
    info = ZipInfo(filename, date_time=(2020, 1, 1, 0, 0, 0))
    info.compress_type = ZIP_DEFLATED
    pack.writestr(info, content)


def stage(destination, cache):
    cache.mkdir(parents=True, exist_ok=True)
    runtime = destination / "runtime"
    runtime.mkdir(parents=True, exist_ok=True)
    with checked_archive(PYTHON, cache) as python:
        for filename in RUNTIME:
            (runtime / filename).write_bytes(python.read(filename))
    with ZipFile(destination / "windows_runner.pyz", "w") as runner:
        member(runner, "__main__.py", (CODE / "windows_runner.py").read_bytes())
    with ZipFile(destination / "worker-data.zip", "w") as worker, checked_archive(PILLOW, cache) as pillow:
        member(worker, "worker.py", (CODE / "windows_worker.py").read_bytes())
        member(worker, "snorca_converter.py", (RESOURCES / "convert").read_bytes())
        member(worker, "munch.py", (RESOURCES / "mange_3mf_any.py").read_bytes())
        for filename in sorted(pillow.namelist()):
            if filename.startswith("PIL/") or ".dist-info/licenses/" in filename:
                if not filename.endswith("/"):
                    member(worker, filename, pillow.read(filename))
    for filename in ("muncher-title.png", "orca_hero.gif", "LICENSE"):
        shutil.copyfile(RESOURCES / filename, destination / filename)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--cache-dir", type=Path)
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="munch-build-") as temp:
        stage(options.destination, options.cache_dir or Path(temp))
