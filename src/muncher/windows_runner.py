"""Stage only selected files, run the bundled worker and deliver its output."""
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import uuid
import zipfile
from pathlib import Path

HERE = Path(sys.argv[0]).resolve().parent
MIB = 1024 * 1024
MODES = {"--active-settings": "active", "--analyze-settings": "analyze", "--review-settings": "review"}


def stage_input(source, target, limit):
    if not source.is_file() or not 0 < source.stat().st_size <= limit:
        raise ValueError("Could not read an input file within the size limit.")
    with source.open("rb") as src, target.open("xb") as dst:
        remaining = limit
        while block := src.read(min(remaining + 1, MIB)):
            remaining -= len(block)
            if remaining < 0:
                raise ValueError("Input grew beyond the size limit.")
            dst.write(block)


def valid_output(path, limit):
    info = path.lstat()
    return (stat.S_ISREG(info.st_mode) and not info.st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT
            and info.st_nlink == 1 and 0 < info.st_size <= limit)


def run(args):
    mode = MODES.get(args[0], "reference") if args else "reference"
    if mode != "reference":
        args = args[1:]
    if len(args) != {"analyze": 2, "review": 4}.get(mode, 3):
        raise ValueError("Expected the source project and target settings for this operation.")
    paths = [Path(arg).absolute() for arg in args]
    src, setup = paths[:2]
    for project in ([src, setup] if mode == "reference" else [src]):
        if project.suffix.lower() != ".3mf" or project.name.lower().endswith(".gcode.3mf"):
            raise ValueError("Select an unsliced 3MF project smaller than 128 MiB.")
    if mode != "analyze":
        destination = paths[2]
        if destination.suffix.lower() != ".3mf" or os.path.lexists(destination):
            raise ValueError("Choose a new .3mf output filename.")
    with tempfile.TemporaryDirectory(prefix="snorca-munch-") as temp:
        stage = Path(temp).resolve()
        runtime = stage / "runtime"
        shutil.copytree(HERE / "runtime", runtime)
        # This private archive is part of the installed app. Third-party 3MF files are parsed only in the worker.
        with zipfile.ZipFile(HERE / "worker-data.zip") as data:
            data.extractall(runtime)
        out = stage / "out"
        out.mkdir()
        stage_input(src, stage / "input.3mf", 128 * MIB)
        if mode == "reference":
            stage_input(setup, stage / "setup.3mf", 128 * MIB)
        else:
            stage_input(setup, stage / "setup.json", 4 * MIB)
        if mode == "review":
            stage_input(paths[3], stage / "options.json", MIB)
        # The slicer ships the broker's MSVC DLLs beside its own launcher.
        # Keep broker DLL lookup independent of the project or shortcut directory.
        app_root = HERE.parent.parent
        broker_env = os.environ.copy()
        if (app_root / "SnorcaMultiAce.exe").is_file():
            broker_env["PATH"] = str(app_root) + os.pathsep + broker_env.get("PATH", "")
        result = subprocess.run([str(HERE / "munch-sandbox.exe"), str(stage), mode, uuid.uuid4().hex],
                                cwd=HERE, env=broker_env, timeout=100, creationflags=subprocess.CREATE_NO_WINDOW)
        report = out / "report.txt"
        if result.returncode or not valid_output(report, 4 * MIB):
            detail = report.read_text(encoding="utf-8")[:400] if report.exists() and valid_output(report, 4 * MIB) else ""
            bootstrap = out / "bootstrap.log"
            if not detail and bootstrap.is_file() and valid_output(bootstrap, MIB):
                lines = bootstrap.read_text(encoding="utf-8", errors="replace").splitlines()
                detail = lines[-1][:400] if lines else ""
            raise ValueError(detail.strip() or "The isolated Windows converter could not complete the operation.")
        if mode != "analyze":
            converted = out / "project.3mf"
            if not valid_output(converted, 128 * MIB):
                raise ValueError("The converter did not produce a valid-sized project.")
            fd, name = tempfile.mkstemp(prefix=".snorca-munch-", dir=destination.parent)
            try:
                with os.fdopen(fd, "wb") as target, converted.open("rb") as source:
                    shutil.copyfileobj(source, target)
                    target.flush()
                    os.fsync(target.fileno())
                # On Windows rename cannot replace an existing destination.
                os.rename(name, destination)
            finally:
                Path(name).unlink(missing_ok=True)
        sys.stdout.buffer.write(report.read_bytes())


if __name__ == "__main__":
    try:
        run(sys.argv[1:])
    except Exception as exc:
        sys.exit(str(exc).replace("\n", " ")[:400])
