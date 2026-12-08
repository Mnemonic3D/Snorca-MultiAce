"""Install or restore per-head calibration on recognized multiACE backends."""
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
GUI = Path("/usr/bin/gui")
PERSISTENCE = Path("/oem/.debug")
EXTRUDER = Path("/home/lava/klipper/klippy/kinematics/extruder.py")
TASK_CONFIG = Path("/home/lava/klipper/klippy/extras/print_task_config.py")
TASK_CONFIG_SHA = "8298babc42526ef4a4026207927e91c52fd1ca5f1e1afe6b1f08b0dbdced82c0"
ACE_HASHES = ("feba0a0f796a49435594faec9612d186d1b82a0893e9bc273090434997db4991",
              "85449e2eba1c927b88077e0827524d70700abf603a72fa4f53202ef000b19eeb")
KLIPPER_MARKER = "SNORCA_CHECK_PA_HEADS"
SERVICE = "/etc/init.d/S98multiace-web"
RELEASES = {
    "1.27b": {"main.py": (
        "0ba6a0b869e1e0f6aa6074a4a2d7e9fe3f13607a59f7c8b59555535b18eb5b42",
        "bae129f01397dfa6eb97d6ca8c297686a9c83155a17a0caa31b76797090d22fd")},
    # Stock backend plus the PAXX build 24 Klipper used on this U1.
    "1.97": {
        "main.py": ("ae7cecf15163ce212364b66fbf2e1bde4c4137ddcf011e56143c13865c608e46", "148b9e10df795ad6a4c5a7bef56a00fcd9e1d43bbc3ffcb0131ac3b3d7817ae3"),
        "extruder.py": ("2085de67fb9a7d6c799a958c2a2ece639cc8f136f9dec792fa68eb2c359ce8f5", "5347e1d9542d67b338445eb514c6e7a88e09cd9cae1ae7e52c30af72f66c09c6"),
        "preflight_core.py": ("18e9ae26a391ad8782002464ea272167b560a26481ccdad915e35781c6bed960", "345d2de1bde9f019086ae0ad7a00f12e967da2e48bcd05570b02e258ee1b5cf5"),
    },
}


RC1_HASHES = {
    "ae7cecf15163ce212364b66fbf2e1bde4c4137ddcf011e56143c13865c608e46": "567cbc5c7015826ac9e1a0fa00c7f8481d2678ad948f6fb5e71e55ba5b27a8b5",
    "2085de67fb9a7d6c799a958c2a2ece639cc8f136f9dec792fa68eb2c359ce8f5": "61cef1a57bbc9e4c92e58b403088509e4a35fe32b702cd85f167e0e698402993",
    "18e9ae26a391ad8782002464ea272167b560a26481ccdad915e35781c6bed960": "4b150b391e5e8a49228677d1b3554f7a695d9070715618eda7c6fa7308a1c5ed",
    "feba0a0f796a49435594faec9612d186d1b82a0893e9bc273090434997db4991": "25d3e4158d7adb24eb0ef5c0c39a1e8176dbad1ffc8ee1ee1742cc0ad397c87c",
}


def recognized(data_hash, hashes):
    return data_hash in hashes or data_hash == RC1_HASHES.get(hashes[0])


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


def target_path(name):
    if name in {"extruder.py", "extruder_ace.py", "extruder_pre_multiace.py"}:
        return EXTRUDER.with_name(name)
    return BACKEND.parent / name


def check_target():
    if os.geteuid() != 0 or not GUI.is_file():
        raise RuntimeError("Root sign-in to a Snapmaker U1 is required.")
    if BACKEND.is_symlink() or not BACKEND.is_file() or not os.access(SERVICE, os.X_OK):
        raise RuntimeError("The standard multiACE web backend or service was not found.")
    main_hash = digest(BACKEND.read_bytes())
    for version, spec in RELEASES.items():
        if not recognized(main_hash, spec["main.py"]):
            continue
        if version == "1.97" and (TASK_CONFIG.is_symlink() or not TASK_CONFIG.is_file()
                                  or digest(TASK_CONFIG.read_bytes()) != TASK_CONFIG_SHA):
            raise RuntimeError("The installed U1 print preferences differ from the supported PAXX firmware.")
        spec = dict(spec)
        ace_template = target_path("extruder_ace.py")
        normal = target_path("extruder_pre_multiace.py")
        has_ace = ace_template.exists() or ace_template.is_symlink()
        has_normal = normal.exists() or normal.is_symlink()
        if version == "1.97" and has_ace != has_normal:
            raise RuntimeError("Incomplete multiACE mode-switch templates. Restore the matching normal and ACE templates before updating.")
        if version == "1.97" and has_ace:
            if EXTRUDER.is_symlink() or not EXTRUDER.is_file():
                raise RuntimeError("The active Klipper extruder is missing or unsupported.")
            # The mode-switch script copies either template over the active
            # extruder. Keep recognized copies in sync in either mode.
            if recognized(digest(EXTRUDER.read_bytes()), ACE_HASHES):
                spec["extruder.py"] = ACE_HASHES
            spec["extruder_ace.py"] = ACE_HASHES
            spec[normal.name] = RELEASES[version]["extruder.py"]
        files = {}
        for name, hashes in spec.items():
            path = target_path(name)
            if path.is_symlink() or not path.is_file():
                raise RuntimeError(f"Missing or unsupported backend file: {name}.")
            data = path.read_bytes()
            if not recognized(digest(data), hashes):
                raise RuntimeError(f"{name} differs from the supported multiACE {version} backend.")
            files[name] = data
        return version, spec, files
    raise RuntimeError("No matching multiACE 1.27b or 1.97 backend was found.")


def split_patch(blob, spec):
    # Separate only the allowlisted files before interpreting any hunks.
    expected = list(spec)
    first = blob.splitlines(keepends=True)
    parts = {}
    for i, line in enumerate(first[:-1]):
        if not line.startswith(b"--- ") or not first[i + 1].startswith(b"+++ "):
            continue
        old = line.split()[1].split(b"/")[-1].decode("ascii")
        new = first[i + 1].split()[1].split(b"/")[-1].decode("ascii")
        if old != new or old not in expected or old in parts:
            raise RuntimeError("Unsupported files in embedded patch.")
        parts[old] = i
    if set(parts) != set(expected):
        raise RuntimeError("Embedded patch is incomplete.")
    result = {}
    starts = list(parts.items())
    for j, (name, start) in enumerate(starts):
        end = starts[j + 1][1] if j + 1 < len(starts) else len(first)
        result[name] = b"".join(first[start:end])
    return result


def apply_patch(original, patch, expected_hash, reverse=False):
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
    if digest(changed) != expected_hash:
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
            directory = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
            try:
                os.fsync(directory)
            finally:
                os.close(directory)
        finally:
            staged.unlink(missing_ok=True)


def live_matches(version, patched):
    try:
        ready = request(7126, "api/health")["status"] == "ok"
        schema = request(7126, "openapi.json")["components"]["schemas"]["_PreflightPrint"]
        if not ready or ("flow_cal_heads" in schema["properties"]) != patched:
            return False
        if version == "1.97":
            active_version = request(7126, "api/version")["web"].split("+", 1)[0]
            if active_version != version:
                return False
            if request(7125, "printer/info")["result"]["state"] != "ready":
                return False
            commands = request(7125, "printer/gcode/help")["result"]
            if not isinstance(commands, dict) or (KLIPPER_MARKER in commands) != patched:
                return False
            if ("SNORCA_CALIBRATE_LOADED_TOOL" in commands) != patched:
                return False
            if patched:
                return request(7126, "api/snorca/pa-version").get("revision") == 2
            return True
        return True
    except (OSError, KeyError, TypeError, AttributeError, ValueError, http.client.HTTPException):
        return False


def restart_and_verify(patched):
    subprocess.run([SERVICE, "restart"], check=True, timeout=60, stdout=sys.stderr)
    for _ in range(12):
        if live_matches("1.27b", patched):
            return
        time.sleep(1)
    raise RuntimeError("The multiACE web service did not come back with the expected print options.")


def update(action, patches):
    version, spec, snapshot = check_target()
    disk = {name: digest(data) for name, data in snapshot.items()}
    stock = all(disk[name] == hashes[0] for name, hashes in spec.items())
    was_patched = all(disk[name] == hashes[1] for name, hashes in spec.items())
    coherent = stock or was_patched
    previous = version == "1.97" and not coherent and all(
        disk[name] == RC1_HASHES.get(hashes[0])
        or ("extruder_ace.py" in spec and name in {"extruder.py", "extruder_pre_multiace.py"}
            and hashes == RELEASES[version]["extruder.py"] and disk[name] == hashes[0])
        for name, hashes in spec.items())
    running_matches = coherent and live_matches(version, was_patched)
    if version == "1.97" and not PERSISTENCE.exists() and action in {"status", "install"}:
        if action == "status":
            return ("locked-stock " if stock else "locked-modified ") + version
        raise RuntimeError("Persistent system changes must be enabled before installing the 1.97 patch.")
    if action == "status":
        if running_matches:
            return ("installed " if was_patched else "available ") + version
        if version == "1.97" and coherent:
            return ("pending-install " if was_patched else "pending-restore ") + version
        return ("upgrade " if previous else "repair ") + version
    if action not in {"install", "remove"}:
        raise RuntimeError("Unknown installer action.")
    want_patched = action == "install"
    if running_matches and want_patched == was_patched:
        return "already installed" if was_patched else "already removed"

    def file_patches(previous_release=False):
        suffix = "-rc1" if previous_release else ""
        parts = split_patch(patches[version + suffix].encode(), RELEASES[version])
        if "extruder_ace.py" in spec:
            normal = parts["extruder.py"]
            ace = split_patch(patches["1.97-ace" + suffix].encode(), {"extruder.py": ACE_HASHES})["extruder.py"]
            parts["extruder_ace.py"] = ace
            if spec["extruder.py"] == ACE_HASHES:
                parts["extruder.py"] = ace
            if "extruder_pre_multiace.py" in spec:
                parts["extruder_pre_multiace.py"] = normal
        return parts

    parts = file_patches()
    prior_parts = file_patches(True) if any(
        disk[name] not in hashes for name, hashes in spec.items()) else {}
    lock_path = BACKEND.with_suffix(".snorca-pa.lock")
    with os.fdopen(os.open(lock_path, os.O_CREAT | os.O_NOFOLLOW | os.O_WRONLY, 0o600), "w") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as err:
            raise RuntimeError("Another Pressure Advance install or restore is in progress.") from err
        if check_target() != (version, spec, snapshot):
            raise RuntimeError("The backend changed while checking it. Sign in again.")
        check_idle()
        original = {}
        replacements = {}
        metadata = {}
        for name, received in snapshot.items():
            hashes = spec[name]
            path = target_path(name)
            metadata[name] = path.stat()
            if disk[name] == hashes[0]:
                original[name] = received
            else:
                patch = parts[name] if disk[name] == hashes[1] else prior_parts[name]
                original[name] = apply_patch(received, patch, hashes[0], reverse=True)
            replacements[name] = (apply_patch(original[name], parts[name], hashes[1])
                                  if want_patched else original[name])
            compile(replacements[name], str(path), "exec")
            # Keep old installs restorable after an in-place firmware upgrade.
            suffix = ".snorca-pa-original" if version == "1.27b" else f".snorca-pa-{version}-original"
            if hashes == ACE_HASHES:
                suffix = ".snorca-pa-1.97-ace-original"
            backup = path.with_suffix(suffix)
            if backup.is_symlink() or (backup.exists() and
                    (not backup.is_file() or backup.read_bytes() != original[name])):
                raise RuntimeError(f"Original backup for {name} does not match multiACE {version}.")
            if want_patched and not backup.exists():
                write_atomic(backup, original[name], metadata[name])

        check_idle()
        if check_target() != (version, spec, snapshot):
            raise RuntimeError("The backend changed before it could be updated.")
        try:
            for name, data in replacements.items():
                if data != snapshot[name]:
                    write_atomic(target_path(name), data, metadata[name])
            if version == "1.27b":
                restart_and_verify(want_patched)
            if check_target() != (version, spec, replacements):
                raise RuntimeError("An installed backend checksum did not match.")
        except (OSError, RuntimeError, subprocess.SubprocessError) as err:
            # After a power cut the next run recognizes either valid digest of
            # each file. A failed repair rolls back to the complete upstream set. A recognized RC1 install rolls back to RC1.
            restore = snapshot if coherent or previous else original
            for name in spec:
                current = target_path(name).read_bytes()
                if current not in (snapshot[name], replacements[name]):
                    raise RuntimeError("Backend changed during update. Check multiACE before retrying.") from err
            for name, data in restore.items():
                path = target_path(name)
                if path.read_bytes() != data:
                    write_atomic(path, data, metadata[name])
            try:
                if version == "1.27b":
                    restart_and_verify(was_patched if coherent else False)
            except (OSError, RuntimeError, subprocess.SubprocessError) as recovery:
                raise RuntimeError("Backend files restored, but the multiACE service needs attention.") from recovery
            raise RuntimeError("The update failed. Restored the previous working file set.") from err
    if version == "1.97" and not live_matches(version, want_patched):
        # Host-only Klipper restarts can strand MCUs on the U1. Let its normal
        # restart sequence load both Python services; confirm them on next login.
        return "pending-install 1.97" if want_patched else "pending-restore 1.97"
    return "installed" if want_patched else "removed"


if __name__ == "__main__":
    try:
        print(update(sys.argv[1], json.load(sys.stdin)))
    except (OSError, RuntimeError, ValueError, SyntaxError, KeyError, IndexError, http.client.HTTPException) as err:
        print(str(err))
        sys.exit(1)
