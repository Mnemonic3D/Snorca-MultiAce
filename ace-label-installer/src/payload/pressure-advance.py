"""Apply or restore the published patch on the exact multiACE 1.27b backend."""
import fcntl
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile
import time

BACKEND = Path("/home/lava/multiace_web/backend/main.py")
SERVICE = "/etc/init.d/S98multiace-web"
ORIGINAL = "0ba6a0b869e1e0f6aa6074a4a2d7e9fe3f13607a59f7c8b59555535b18eb5b42"
PATCHED = "bae129f01397dfa6eb97d6ca8c297686a9c83155a17a0caa31b76797090d22fd"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def request(port, endpoint):
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=3)
    try:
        connection.request("GET", "/" + endpoint)
        response = connection.getresponse()
        if response.status != 200:
            raise OSError(f"Printer service on port {port} returned HTTP {response.status}.")
        return json.loads(response.read(2 * 1024 * 1024))
    finally:
        connection.close()


def check_idle():
    state = request(7125, "printer/objects/query?print_stats&idle_timeout")["result"]["status"]
    if (state["print_stats"]["state"] not in {"standby", "complete", "cancelled", "error"}
            or state["idle_timeout"]["state"] not in {"Idle", "Ready"}):
        raise RuntimeError("Wait until the U1 is idle and try again.")


def check_target():
    if os.geteuid() != 0 or not Path("/usr/bin/gui").is_file():
        raise RuntimeError("Root sign-in to a Snapmaker U1 is required.")
    if BACKEND.is_symlink() or not BACKEND.is_file() or not os.access(SERVICE, os.X_OK):
        raise RuntimeError("The standard multiACE web backend or service was not found.")
    data = BACKEND.read_bytes()
    if digest(data) not in {ORIGINAL, PATCHED}:
        raise RuntimeError("This backend does not match the supported multiACE 1.27b build.")
    return data


def apply_patch(original, patch, reverse=False):
    lines = original.splitlines(keepends=True)
    result = []
    cursor = 0
    remove, add = (b"+", b"-") if reverse else (b"-", b"+")
    for line in patch.splitlines(keepends=True)[2:]:
        hunk = re.match(rb"@@ -(\d+)(?:,\d+)? \+(\d+)(?:,\d+)? @@", line)
        if hunk:
            start = int(hunk[2 if reverse else 1]) - 1
            if start < cursor:
                raise RuntimeError("Invalid patch position.")
            result.extend(lines[cursor:start])
            cursor = start
            continue
        if line[:1] in (b" ", remove):
            if lines[cursor] != line[1:]:
                raise RuntimeError("Patch context did not match.")
            cursor += 1
        if line[:1] in (b" ", add):
            result.append(line[1:])
    result.extend(lines[cursor:])
    changed = b"".join(result)
    if digest(changed) != (ORIGINAL if reverse else PATCHED):
        raise RuntimeError("The resulting backend did not match the verified checksum.")
    return changed


def write_atomic(path, data, metadata):
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".snorca-pa-", delete=False) as temp:
        staged = Path(temp.name)
        try:
            os.fchown(temp.fileno(), metadata.st_uid, metadata.st_gid)
            os.fchmod(temp.fileno(), stat.S_IMODE(metadata.st_mode))
            temp.write(data)
            temp.flush()
            os.fsync(temp.fileno())
            os.replace(staged, path)
        finally:
            staged.unlink(missing_ok=True)


def restart_and_verify(patched):
    subprocess.run([SERVICE, "restart"], check=True, timeout=60, stdout=sys.stderr)
    for _ in range(12):
        try:
            ready = request(7126, "api/health")["status"] == "ok"
            schema = request(7126, "openapi.json")["components"]["schemas"]["_PreflightPrint"]
            if ready and ("flow_cal_heads" in schema["properties"]) == patched:
                return
        except (OSError, KeyError, ValueError, http.client.HTTPException):
            pass
        time.sleep(1)
    raise RuntimeError("The multiACE web service did not come back with the expected print options.")


def update(action, patch):
    original = check_target()
    current_patched = digest(original) == PATCHED
    if action == "status":
        return "installed" if current_patched else "available"
    if action not in {"install", "remove"}:
        raise RuntimeError("Unknown installer action.")
    if (action == "install") == current_patched:
        return "already installed" if current_patched else "already removed"

    lock_path = BACKEND.with_suffix(".snorca-pa.lock")
    backup = BACKEND.with_suffix(".snorca-pa-original")
    with os.fdopen(os.open(lock_path, os.O_CREAT | os.O_NOFOLLOW | os.O_WRONLY, 0o600), "w") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as err:
            raise RuntimeError("Another Pressure Advance install or restore is in progress.") from err
        if check_target() != original:
            raise RuntimeError("The backend changed while checking it. Sign in again.")
        check_idle()
        metadata = BACKEND.stat()
        if action == "install":
            replacement = apply_patch(original, patch)
            if backup.is_symlink():
                raise RuntimeError("The backup path is not a regular file.")
            if backup.exists() and (not backup.is_file() or backup.read_bytes() != original):
                raise RuntimeError("An existing backup does not match this backend.")
            if not backup.exists():
                write_atomic(backup, original, metadata)
        else:
            if backup.is_symlink() or (backup.exists() and not backup.is_file()):
                raise RuntimeError("The original backup path is not a regular file.")
            # A manual .12-test patch may already be installed without an installer backup.
            replacement = backup.read_bytes() if backup.exists() else apply_patch(original, patch, reverse=True)
            if digest(replacement) != ORIGINAL:
                raise RuntimeError("The original backup checksum did not match.")
        compile(replacement, str(BACKEND), "exec")
        check_idle()
        if check_target() != original:
            raise RuntimeError("The backend changed before it could be updated.")
        write_atomic(BACKEND, replacement, metadata)
        try:
            restart_and_verify(action == "install")
            if check_target() != replacement:
                raise RuntimeError("The installed backend checksum did not match.")
        except (OSError, RuntimeError, subprocess.SubprocessError) as err:
            if BACKEND.read_bytes() != replacement:
                raise RuntimeError("The backend changed during restart. Check multiACE before trying again.") from err
            write_atomic(BACKEND, original, metadata)
            try:
                restart_and_verify(current_patched)
            except (OSError, RuntimeError, subprocess.SubprocessError) as recovery:
                raise RuntimeError("Original files restored, but the multiACE service still needs attention.") from recovery
            raise RuntimeError("The update did not start correctly. Restored the previous backend.") from err
    return "installed" if action == "install" else "removed"


if __name__ == "__main__":
    try:
        print(update(sys.argv[1], sys.stdin.buffer.read()))
    except (OSError, RuntimeError, ValueError, SyntaxError, KeyError, IndexError, http.client.HTTPException) as err:
        print(str(err))
        sys.exit(1)
