"""Stage or restore the Snorca compressed upload receiver on a supported U1."""
from contextlib import contextmanager
import fcntl
import hashlib
import http.client
import json
import os
from pathlib import Path
import re
import stat
import sys
import tempfile

BACKEND = Path('/home/lava/multiace_web/backend/main.py')
GUI = Path('/usr/bin/gui')
PERSISTENCE = Path('/oem/.debug')
SERVICE = Path('/etc/init.d/S98multiace-web')
ROUTE = '/api/preflight/gzip-v1'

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


# The unified installer supplies its exact release-to-payload mapping.
# Standalone receiver invocations require their original release identity.
profile_version = str


def active_receiver(version, require_large=False):
    if profile_version(request(7126, 'api/version')['web'].split('+', 1)[0]) != version:
        raise ValueError('The running multiACE version differs from the source.')
    conn = http.client.HTTPConnection('127.0.0.1', 7126, timeout=4)
    try:
        conn.request('GET', ROUTE)
        response = conn.getresponse()
        if response.status == 404:
            return False
        if response.status == 200:
            caps = json.loads(response.read(8192))
            if caps.get('protocol') == 'snorca-gzip-v1' and isinstance(caps.get('max_size'), int) and caps['max_size'] > 0:
                return not require_large or caps.get('large_file_guard') == 1
        raise ValueError('Unrecognized receiver capability. Check multiACE service health.')
    finally:
        conn.close()


@contextmanager
def firmware_lock():
    with os.fdopen(os.open(BACKEND.with_suffix('.snorca-pa.lock'), os.O_CREAT|os.O_NOFOLLOW|os.O_WRONLY, 0o600), 'w') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX|fcntl.LOCK_NB)
        yield


def update(action, variants, lock=firmware_lock, before_replace=None):
    if action not in ('install','remove','status'):
        raise ValueError('Unknown installer operation.')
    if os.geteuid() != 0 or not GUI.is_file() or BACKEND.is_symlink() or not BACKEND.is_file() or not os.access(SERVICE, os.X_OK):
        raise ValueError('Sign in as root on a supported Snapmaker U1.')
    with lock():
        raw = BACKEND.read_bytes()
        current = digest(raw)
        match = next(((s,v) for s,v in variants.items() if current in (s,v['result'],v.get('previous_result'))), None)
        if match is None:
            raise ValueError('Unrecognized main.py. A verified MultiACE backend is required.')
        stock, entry = match
        version = entry['version']
        active = active_receiver(version)
        previous = entry.get('previous_result')
        installed = current == entry['result']
        upgrading = current == previous
        if action == 'status' and upgrading:
            return 'upgrade ' + version
        desired = action == 'install'
        target = entry['result'] if desired else stock
        if action != 'status' and current != target:
            if desired and not PERSISTENCE.is_file():
                raise ValueError('Enable persistent changes on the U1 before installing.')
            if upgrading:
                original = apply_patch(raw, entry['previous_patch'].encode('utf8'), stock, reverse=True)
                data = apply_patch(original, entry['patch'].encode('utf8'), target) if desired else original
            else:
                data = apply_patch(raw, entry['patch'].encode('utf8'), target, reverse=not desired)
            compile(data, str(BACKEND),'exec')
            check_idle()
            if BACKEND.is_symlink() or BACKEND.read_bytes() != raw:
                raise ValueError('Backend changed. Check printer again.')
            metadata = BACKEND.stat()
            if before_replace:
                before_replace()
            try:
                write_atomic(BACKEND,data,metadata)
                if digest(BACKEND.read_bytes()) != target:
                    raise OSError('On-disk verification failed.')
            except OSError:
                # A failure after replacement (e.g. directory fsync) may leave
                # a complete new image. Revert only our own resulting file.
                if not BACKEND.is_symlink() and BACKEND.read_bytes() == data:
                    write_atomic(BACKEND,raw,metadata)
                raise
            installed = desired
        ready = active
        if installed and entry.get('large_file_guard'):
            ready = active and active_receiver(version, require_large=True)
        state = ('installed' if ready else 'pending-install') if installed else ('pending-restore' if active else 'available')
        return state + ' ' + version


if __name__ == '__main__':
    try:
        print(update(sys.argv[1],json.load(sys.stdin)))
    except Exception as error:
        print(str(error))
        sys.exit(1)
