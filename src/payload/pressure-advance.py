"""Install or restore per-head calibration on recognized multiACE backends."""
from contextlib import contextmanager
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
KLIPPER_EXTRAS = TASK_CONFIG.parent
MOONRAKER_APIS = Path("/home/lava/moonraker/moonraker/components/klippy_apis.py")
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

# Both official v2.00 distributions share the backend and mode-switch
# templates. Only the pinned PAXX build 24 print configuration is supported.
RELEASES["2.00"] = {
    "main.py": ("f501dbdb9ec58989f464c4d2a2b34038b165291cd59dabed200efd4d69b3a24b", "4a72a613a600d4a63afaf07dde1c548bced847156cd0740fcaced0ab17281758"),
    "extruder.py": (RELEASES["1.97"]["extruder.py"][0], "e41f4268fc926ab1be9fe86024da8e9a93afecd30f087df75e60dad71542c005"),
    "preflight_core.py": ("82eb15e8793d1b88deacf8c260308d67cf787c827f5619ef6c63bf24cadeae6b", "fcb1cd494ecf123a4c65b63bc9086745e2e33b40c32de2c3ea2ee69c6ffe0888"),
}
BASE_RELEASES = {version: dict(spec) for version, spec in RELEASES.items()}
JOB_GUARD = {}
MOONRAKER_GUARD_FILES = {"klippy_apis.py", "klippy_connection.py"}
JOB_GUARD_FILES = {"pause_resume.py", "print_stats.py", "virtual_sdcard.py"} | MOONRAKER_GUARD_FILES
JOB_GUARD_COMMANDS = {"SNORCA_START_JOB", "SNORCA_CANCEL_JOB_IF_CURRENT"}

ACE_HASHES_BY_RELEASE = {"1.97": ACE_HASHES, "2.00": (ACE_HASHES[0], "6d82f020b6037ae47fb4e76b7c446d717b76f7184ec00f1d065e0a08b0340ab1")}
KLIPPER_RELEASES = set(ACE_HASHES_BY_RELEASE)


PLATFORM = None

RC1_HASHES = {
    "ae7cecf15163ce212364b66fbf2e1bde4c4137ddcf011e56143c13865c608e46": "567cbc5c7015826ac9e1a0fa00c7f8481d2678ad948f6fb5e71e55ba5b27a8b5",
    "2085de67fb9a7d6c799a958c2a2ece639cc8f136f9dec792fa68eb2c359ce8f5": "61cef1a57bbc9e4c92e58b403088509e4a35fe32b702cd85f167e0e698402993",
    "18e9ae26a391ad8782002464ea272167b560a26481ccdad915e35781c6bed960": "4b150b391e5e8a49228677d1b3554f7a695d9070715618eda7c6fa7308a1c5ed",
    "feba0a0f796a49435594faec9612d186d1b82a0893e9bc273090434997db4991": "25d3e4158d7adb24eb0ef5c0c39a1e8176dbad1ffc8ee1ee1742cc0ad397c87c",
}


# Standalone release archives share the 2.00 patch targets. The installed
# ace.py fingerprint ties each accepted API version to its actual provider.
SHARED_PROVIDER_DRIVERS = {
    "1.99": "059836a3c7857936146fba566ace905fbafb171292b44fcd5cb89821d4ed9a61",
    "1.99.1": "8a0de733b0a64c0f731d3961f405e4b622b40b45feb18a76ed9690f1e632dba9",
}


LEGACY_PROVIDER_DRIVERS = {
    "1.97": "2ea0136cf7137ccda0471ef4ed33fcf0f080e96a83e19e1dd83166a5891a8dca",
    "2.00": "3684af5bbfe2a736c681ce0a28b0f4638a7fb05f9d82fb09e40fc4890d6a2fee",
    **SHARED_PROVIDER_DRIVERS,
}


def profile_version(runtime_version):
    if runtime_version in SHARED_PROVIDER_DRIVERS:
        driver = KLIPPER_EXTRAS / "ace.py"
        if (driver.is_symlink() or not driver.is_file()
                or digest(driver.read_bytes()) != SHARED_PROVIDER_DRIVERS[runtime_version]):
            raise ValueError("The running MultiACE version differs from the installed ACE driver.")
        return "2.00"
    if PLATFORM and PLATFORM["ace_module"] in SHARED_PROVIDER_DRIVERS.values():
        raise ValueError("The running MultiACE version differs from the installed ACE driver.")
    return runtime_version


def configure_platform(req):
    """Select one complete firmware manifest. Each invocation has its own module."""
    global PLATFORM, RELEASES, BASE_RELEASES, ACE_HASHES_BY_RELEASE, KLIPPER_RELEASES, TASK_CONFIG_SHA
    paths = (TASK_CONFIG, KLIPPER_EXTRAS / "ace.py", target_path("klippy_connection.py"))
    if any(path.is_symlink() or not path.is_file() for path in paths):
        return
    task, ace_module, connection = (digest(path.read_bytes()) for path in paths)
    matches = [entry for entry in req.get("Platforms", {}).values()
               if task == entry["firmware"]["print_task_config.py"]
               and (ace_module == entry["ace_module"] or
                    (entry["version"] == "2.00" and ace_module in SHARED_PROVIDER_DRIVERS.values()))
               and connection in (entry["klipper"]["klippy_connection.py"]["original"],
                                  entry["klipper"]["klippy_connection.py"]["result"])]
    if not matches:
        return
    if len(matches) != 1:
        raise ValueError("The firmware matches multiple bundled profiles.")
    PLATFORM = dict(matches[0], ace_module=ace_module)
    version = PLATFORM["version"]
    normal, ace = PLATFORM["normal"], PLATFORM["ace"]
    new_base = dict(BASE_RELEASES["2.00"])
    # These packages ship the same backend, preflight and direct-feed processor
    # as 2.00. Platform-specific templates remain separately pinned.
    pressure = split_patch(req["Pressure"]["2.00"].encode(), new_base)
    pressure["extruder.py"] = normal["patch"].encode()
    req["Pressure"][version] = b"".join(pressure.values()).decode()
    req["Pressure"][version + "-ace"] = ace["patch"]
    new_base["extruder.py"] = (normal["original"], normal["result"])
    BASE_RELEASES = {version: new_base}
    RELEASES = {version: dict(new_base)}
    ACE_HASHES_BY_RELEASE = {version: (ace["original"], ace["result"])}
    KLIPPER_RELEASES = {version}
    TASK_CONFIG_SHA = task
    main_variants = req["JobGuard"]["main"]
    selected_guard = main_variants.get(version, main_variants["2.00"])
    if version == "2.01":
        selected_guard = dict(selected_guard, previous=main_variants["2.00"])
    req["JobGuard"] = {"firmware": PLATFORM["firmware"], "klipper": PLATFORM["klipper"],
                       "main": {version: selected_guard}}
    req["Receiver"] = {sha: dict(entry, version=version) for sha, entry in req["Receiver"].items()
                       if entry["version"] in {"2.00", version}}
    speed = json.loads(req["Speed"]["hashes"])
    speed[version] = speed["2.00"]
    req["Speed"]["hashes"] = json.dumps(speed)
    req["Speed"][version] = req["Speed"]["2.00"]
    if "2.00-previous" in req["Speed"]:
        req["Speed"][version + "-previous"] = req["Speed"]["2.00-previous"]


def configure_job_guard(payload):
    # Only enabled by the current unified Companion. Existing Pressure
    # Advance installers still operate on their original, pinned file set.
    if JOB_GUARD:
        raise RuntimeError("The print cancellation patch is already configured.")
    # A printer without a selected platform uses only the legacy variants.
    if PLATFORM is None:
        payload = dict(payload, main={k: v for k, v in payload["main"].items() if k in KLIPPER_RELEASES})
    if set(payload["main"]) != KLIPPER_RELEASES or set(payload["klipper"]) != JOB_GUARD_FILES:
        raise RuntimeError("The bundled print cancellation patch is incomplete.")
    for version in KLIPPER_RELEASES:
        item = payload["main"][version]
        if item["original"] != BASE_RELEASES[version]["main.py"][1]:
            raise RuntimeError("The bundled print cancellation patch has the wrong MultiACE base.")
        RELEASES[version]["main.py"] = BASE_RELEASES[version]["main.py"][0], item["result"]
        for name, file in payload["klipper"].items():
            if file["original"] != payload["firmware"][name]:
                raise RuntimeError("The bundled print cancellation patch has the wrong PAXX base.")
            RELEASES[version][name] = file["original"], file["result"]
    JOB_GUARD.update(payload)


def recognized(data_hash, hashes):
    for version in KLIPPER_RELEASES:
        if (JOB_GUARD and hashes == RELEASES[version]["main.py"]
                and data_hash in {JOB_GUARD["main"][version]["original"],
                                  JOB_GUARD["main"][version].get("previous", {}).get("result")}):
            return True
    if PLATFORM is not None:
        return data_hash in hashes
    if data_hash in hashes or data_hash == RC1_HASHES.get(hashes[0]):
        return True
    # An upgrade may leave the already-patched v1.97 Klipper files in place.
    return ((hashes == RELEASES["2.00"]["extruder.py"] and data_hash == RELEASES["1.97"]["extruder.py"][1])
            or (hashes == ACE_HASHES_BY_RELEASE["2.00"] and data_hash == ACE_HASHES[1]))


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
    if name in MOONRAKER_GUARD_FILES:
        return MOONRAKER_APIS.with_name(name)
    if name in JOB_GUARD_FILES:
        return KLIPPER_EXTRAS / name
    if name in {"extruder.py", "extruder_ace.py", "extruder_pre_multiace.py"}:
        return EXTRUDER.with_name(name)
    return BACKEND.parent / name


@contextmanager
def firmware_lock():
    path = BACKEND.with_suffix(".snorca-pa.lock")
    with os.fdopen(os.open(path, os.O_CREAT | os.O_NOFOLLOW | os.O_WRONLY, 0o600), "w") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as err:
            raise RuntimeError("Another firmware update is in progress.") from err
        yield


def check_target(main_override=None):
    if os.geteuid() != 0 or not GUI.is_file():
        raise RuntimeError("Root sign-in to a Snapmaker U1 is required.")
    if BACKEND.is_symlink() or not BACKEND.is_file() or not os.access(SERVICE, os.X_OK):
        raise RuntimeError("The standard multiACE web backend or service was not found.")
    main_hash = digest(BACKEND.read_bytes() if main_override is None else main_override)
    for version, spec in RELEASES.items():
        if not recognized(main_hash, spec["main.py"]):
            continue
        if version in KLIPPER_RELEASES and (TASK_CONFIG.is_symlink() or not TASK_CONFIG.is_file()
                                  or digest(TASK_CONFIG.read_bytes()) != TASK_CONFIG_SHA):
            raise RuntimeError("The installed U1 print preferences differ from the supported PAXX firmware.")
        if JOB_GUARD and version in KLIPPER_RELEASES:
            if PLATFORM:
                expected_driver = PLATFORM["ace_module"]
            else:
                runtime_version = request(7126, "api/version")["web"].split("+", 1)[0]
                if profile_version(runtime_version) != version:
                    raise RuntimeError("The installed files and running MultiACE version differ.")
                expected_driver = LEGACY_PROVIDER_DRIVERS.get(runtime_version)
            ace_module = KLIPPER_EXTRAS / "ace.py"
            if (ace_module.is_symlink() or not ace_module.is_file()
                    or digest(ace_module.read_bytes()) != expected_driver):
                raise RuntimeError("The installed MultiACE module differs from its firmware profile.")
        if JOB_GUARD and version in KLIPPER_RELEASES:
            prerequisites = [KLIPPER_EXTRAS.parent / "gcode.py", KLIPPER_EXTRAS.parent / "webhooks.py",
                             KLIPPER_EXTRAS / "bed_mesh.py", KLIPPER_EXTRAS / "flow_calibrator.py"]
            for path in prerequisites:
                if (path.is_symlink() or not path.is_file()
                        or digest(path.read_bytes()) != JOB_GUARD["firmware"][path.name]):
                    raise RuntimeError(f"{path.name} differs from the supported PAXX firmware.")
        spec = dict(spec)
        ace_template = target_path("extruder_ace.py")
        normal = target_path("extruder_pre_multiace.py")
        has_ace = ace_template.exists() or ace_template.is_symlink()
        has_normal = normal.exists() or normal.is_symlink()
        # Before the first mode switch, the firmware ships the stock active
        # extruder and ACE template only. Its switch copies active to normal.
        first_switch = (PLATFORM is not None and has_ace and not has_normal
                        and not EXTRUDER.is_symlink() and EXTRUDER.is_file()
                        and digest(EXTRUDER.read_bytes()) in spec["extruder.py"])
        if PLATFORM is not None and not has_ace:
            raise RuntimeError("Missing required ACE mode-switch template.")
        if version in KLIPPER_RELEASES and has_ace != has_normal and not first_switch:
            raise RuntimeError("Incomplete multiACE mode-switch templates. Restore the matching normal and ACE templates before updating.")
        if version in KLIPPER_RELEASES and has_ace:
            if EXTRUDER.is_symlink() or not EXTRUDER.is_file():
                raise RuntimeError("The active Klipper extruder is missing or unsupported.")
            # The mode-switch script copies either template over the active
            # extruder. Keep recognized copies in sync in either mode.
            ace_hashes = ACE_HASHES_BY_RELEASE[version]
            if recognized(digest(EXTRUDER.read_bytes()), ace_hashes):
                spec["extruder.py"] = ace_hashes
            spec["extruder_ace.py"] = ace_hashes
            if has_normal:
                spec[normal.name] = RELEASES[version]["extruder.py"]
        files = {}
        for name, hashes in spec.items():
            path = target_path(name)
            if path.is_symlink() or not path.is_file():
                raise RuntimeError(f"Missing or unsupported backend file: {name}.")
            data = main_override if name == "main.py" and main_override is not None else path.read_bytes()
            if not recognized(digest(data), hashes):
                raise RuntimeError(f"{name} differs from the supported multiACE {version} backend.")
            files[name] = data
        return version, spec, files
    raise RuntimeError("No matching MultiACE backend was found for the validated firmware profile.")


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
        health = request(7126, "api/health")
        ready = health["status"] == "ok"
        schema = request(7126, "openapi.json")["components"]["schemas"]["_PreflightPrint"]
        if not ready or ("flow_cal_heads" in schema["properties"]) != patched:
            return False
        if version == "2.01" and JOB_GUARD:
            advertised = type(health.get("snorca_required_job_guard")) is int and health["snorca_required_job_guard"] == 1
            if advertised != patched or ("snorca_required_job_guard_epoch" in schema["properties"]) != patched:
                return False
        if version in KLIPPER_RELEASES:
            active_version = request(7126, "api/version")["web"].split("+", 1)[0]
            if profile_version(active_version) != version:
                return False
            if request(7125, "printer/info")["result"]["state"] != "ready":
                return False
            commands = request(7125, "printer/gcode/help")["result"]
            if not isinstance(commands, dict) or (KLIPPER_MARKER in commands) != patched:
                return False
            if ("SNORCA_CALIBRATE_LOADED_TOOL" in commands) != patched:
                return False
            if JOB_GUARD:
                actual = JOB_GUARD_COMMANDS.intersection(commands)
                if actual != (JOB_GUARD_COMMANDS if patched else set()):
                    return False
                if patched:
                    result = request(7125, "printer/objects/query?print_stats=snorca_job_guard_epoch")
                    epoch = result["result"]["status"]["print_stats"].get("snorca_job_guard_epoch")
                    if not isinstance(epoch, str) or re.fullmatch(r"[0-9a-f]{32}", epoch) is None:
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


def update_speed(action, patches, lock=firmware_lock, before_replace=None):
    if action not in {"status", "install", "remove"}:
        raise RuntimeError("Unknown direct-feed action.")
    if os.geteuid() != 0 or not GUI.is_file():
        raise RuntimeError("Root sign-in to a Snapmaker U1 is required.")
    version = profile_version(request(7126, "api/version")["web"].split("+", 1)[0])
    if version not in KLIPPER_RELEASES:
        raise RuntimeError("Direct-feed preparation requires a recognized MultiACE firmware profile.")
    spec = json.loads(patches["hashes"])[version]
    path = BACKEND.with_name("post_process_virtual_toolheads.py")
    stock, patched = spec["stock_sha256"], spec["patched_sha256"]
    previous = spec.get("previous_patched_sha256")

    def active_hash():
        source = request(7126, "api/preflight/pysrc")["postprocess"]
        return digest(source.encode("utf-8"))

    def snapshot():
        if path.is_symlink() or not path.is_file():
            raise RuntimeError("The standard multiACE processor was not found.")
        data = path.read_bytes()
        if digest(data) not in (stock, patched, previous) or digest(data) != active_hash():
            raise RuntimeError("The running multiACE processor does not match a supported file.")
        return data

    data = snapshot()
    current = digest(data)
    desired = patched if action == "install" else stock
    def status(file_hash):
        return ("installed " if file_hash == patched else "upgrade " if file_hash == previous else "available ") + version
    if action == "status" or desired == current:
        return status(current)
    if action == "install" and not PERSISTENCE.is_file():
        raise RuntimeError("Enable PAXX persistence before installing this update.")
    patch = patches[version].encode("utf-8")
    if digest(patch) != spec["patch_sha256"]:
        raise RuntimeError("The bundled direct-feed patch checksum does not match.")
    if current == previous:
        old_patch = patches[version + "-previous"].encode("utf-8")
        if digest(old_patch) != spec["previous_patch_sha256"]:
            raise RuntimeError("The previously released direct-feed patch checksum does not match.")
        restored = apply_patch(data, old_patch, stock, reverse=True)
        changed = restored if action == "remove" else apply_patch(restored, patch, patched)
    else:
        changed = apply_patch(data, patch, desired, reverse=action == "remove")
    compile(changed, str(path), "exec")
    # Use the same firmware lock as the PA installer. Replace a single regular
    # file, then verify the source actually served by the running web backend.
    with lock():
        if snapshot() != data:
            raise RuntimeError("The processor changed during the update. Check its status again.")
        check_idle()
        metadata = path.stat()
        if before_replace:
            before_replace()
        write_atomic(path, changed, metadata)
        try:
            if snapshot() != changed:
                raise RuntimeError("The backend did not select the updated source.")
        except (OSError, KeyError, ValueError, RuntimeError, http.client.HTTPException):
            if path.is_symlink() or path.read_bytes() != changed:
                raise RuntimeError("Processor changed during verification. Check its status again.")
            write_atomic(path, data, metadata)
            raise RuntimeError("Verification failed. The previous processor was restored.")
    return status(desired)


def update(action, patches, lock=firmware_lock, main_override=None, before_replace=None, progress=None):
    if main_override is not None and action != "status":
        raise ValueError("Virtual backend content is only allowed for a status check.")
    if action.startswith("speed-"):
        return update_speed(action[6:], patches, lock)
    version, spec, snapshot = check_target(main_override)
    disk = {name: digest(data) for name, data in snapshot.items()}
    stock = all(disk[name] == hashes[0] for name, hashes in spec.items())
    was_patched = all(disk[name] == hashes[1] for name, hashes in spec.items())
    coherent = stock or was_patched
    previous = version == "1.97" and not coherent and all(
        disk[name] == RC1_HASHES.get(hashes[0])
        or (name in JOB_GUARD_FILES and disk[name] == hashes[0])
        or ("extruder_ace.py" in spec and name in {"extruder.py", "extruder_pre_multiace.py"}
            and hashes == RELEASES[version]["extruder.py"] and disk[name] == hashes[0])
        for name, hashes in spec.items())
    upgrading_guard = JOB_GUARD.get("main", {}).get(version)
    if upgrading_guard and not coherent:
        previous = previous or all(
            disk[name] == (upgrading_guard["original"] if name == "main.py"
                           else hashes[0] if name in JOB_GUARD_FILES else hashes[1])
            for name, hashes in spec.items())
    if upgrading_guard and "previous" in upgrading_guard and not coherent:
        previous = previous or all(
            disk[name] == (upgrading_guard["previous"]["result"] if name == "main.py" else hashes[1])
            for name, hashes in spec.items())
    running_matches = coherent and live_matches(version, was_patched)
    if version in KLIPPER_RELEASES and not PERSISTENCE.exists() and action in {"status", "install"}:
        if action == "status":
            return ("locked-stock " if stock else "locked-modified ") + version
        raise RuntimeError(f"Persistent system changes must be enabled before installing the {version} patch.")
    if action in {"check-reboot-install", "check-reboot-restore"}:
        installing = action == "check-reboot-install"
        if (version not in KLIPPER_RELEASES or not coherent or was_patched != installing
                or running_matches or (installing and not PERSISTENCE.exists())):
            raise RuntimeError("Printer state changed. Check Pressure Advance status again.")
        check_idle()
        return "ready-to-reboot"
    if action == "status":
        if running_matches:
            return ("installed " if was_patched else "available ") + version
        if version in KLIPPER_RELEASES and coherent:
            return ("pending-install " if was_patched else "pending-restore ") + version
        return ("upgrade " if previous else "repair ") + version
    if action not in {"install", "remove"}:
        raise RuntimeError("Unknown installer action.")
    want_patched = action == "install"
    if running_matches and want_patched == was_patched:
        return "already installed" if was_patched else "already removed"

    def file_patches(patch_version, suffix=""):
        parts = split_patch(patches[patch_version + suffix].encode(), BASE_RELEASES[patch_version])
        if "extruder_ace.py" in spec:
            normal = parts["extruder.py"]
            ace = split_patch(patches[patch_version + "-ace" + suffix].encode(), {"extruder.py": ACE_HASHES_BY_RELEASE[patch_version]})["extruder.py"]
            parts["extruder_ace.py"] = ace
            if spec["extruder.py"] == ACE_HASHES_BY_RELEASE[version]:
                parts["extruder.py"] = ace
            if "extruder_pre_multiace.py" in spec:
                parts["extruder_pre_multiace.py"] = normal
        return parts

    parts = file_patches(version)
    guard = JOB_GUARD.get("main", {}).get(version)
    if guard:
        parts.update({name: item["patch"].encode()
                      for name, item in JOB_GUARD["klipper"].items()})
    legacy = {}
    with lock():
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
            got = disk[name]
            destination = hashes[1]
            if guard and name == "main.py":
                destination = guard["original"]
                installed_guard = guard.get("previous", {}) if got == guard.get("previous", {}).get("result") else guard
                if got == installed_guard["result"]:
                    received = apply_patch(received, installed_guard["patch"].encode(), destination, reverse=True)
                    got = destination
            if got == hashes[0]:
                original[name] = received
            else:
                if got == destination:
                    patch = parts[name]
                else:
                    suffix = "-rc1" if got == RC1_HASHES.get(hashes[0]) else ""
                    if suffix not in legacy:
                        legacy[suffix] = file_patches("1.97", suffix)
                    patch = legacy[suffix][name]
                original[name] = apply_patch(received, patch, hashes[0], reverse=True)
            replacements[name] = (apply_patch(original[name], parts[name], destination)
                                  if want_patched else original[name])
            if guard and name == "main.py" and want_patched:
                replacements[name] = apply_patch(replacements[name], guard["patch"].encode(), hashes[1])
            compile(replacements[name], str(path), "exec")
            # Keep old installs restorable after an in-place firmware upgrade.
            suffix = ".snorca-pa-original" if version == "1.27b" else f".snorca-pa-{version}-original"
            if hashes == ACE_HASHES_BY_RELEASE.get(version):
                suffix = f".snorca-pa-{version}-ace-original"
            if PLATFORM is not None:
                # The same MultiACE version can ship several PAXX originals.
                suffix = f".snorca-pa-{version}-{hashes[0]}-original"
            if progress:
                progress("backup")
            backup = path.with_suffix(suffix)
            if backup.is_symlink() or (backup.exists() and
                    (not backup.is_file() or backup.read_bytes() != original[name])):
                raise RuntimeError(f"Original backup for {name} does not match multiACE {version}.")
            if want_patched and not backup.exists():
                write_atomic(backup, original[name], metadata[name])

        check_idle()
        if check_target() != (version, spec, snapshot):
            raise RuntimeError("The backend changed before it could be updated.")
        if before_replace:
            before_replace()
        try:
            if progress:
                progress("compat")
            for name, data in replacements.items():
                if data != snapshot[name]:
                    write_atomic(target_path(name), data, metadata[name])
            if version == "1.27b":
                restart_and_verify(want_patched)
            if progress:
                progress("verify")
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
    if version in KLIPPER_RELEASES and not live_matches(version, want_patched):
        # Host-only Klipper restarts can strand MCUs on the U1. Let its normal
        # restart sequence load both Python services; confirm them on next login.
        return ("pending-install " if want_patched else "pending-restore ") + version
    return "installed" if want_patched else "removed"


if __name__ == "__main__":
    try:
        print(update(sys.argv[1], json.load(sys.stdin)))
    except (OSError, RuntimeError, ValueError, SyntaxError, KeyError, IndexError, http.client.HTTPException) as err:
        print(str(err))
        sys.exit(1)
