"""Stage one pinned image under a device lock. Uses firmware-probe.py's bounded client."""
import secrets
import contextlib
import fcntl
import math
import select
import shutil
import stat
import subprocess
import time

BIN_BYTES = 268389986
BIN_DIGEST = "97b0d405347b5dac6e8df4af58a2293c875fce0a20d94a533b582b386b3cc3e0"
UPDATER = "/home/lava/bin/systemUpgrade.sh"
UPDATER_DIGEST = "0165f5b8afa722cfb5c33e4e37e14d3bf0dce5c9a29fc9967572cb84fd0322d4"
HEATERS = ("extruder", "extruder1", "extruder2", "extruder3", "heater_bed")
HEATER_URL = ":7125/printer/objects/query?heaters&" + "&".join(HEATERS)
STATE_URL = ":7125/printer/objects/query?machine_state_manager"
HISTORY_URL = ":7125/server/gcode_store?count=100"
HELP_URL = ":7125/printer/gcode/help"
ENDPOINTS = ENDPOINTS | {HEATER_URL, STATE_URL, HISTORY_URL, HELP_URL}


def machine_state():
    return get(STATE_URL)["result"]["status"]["machine_state_manager"]["main_state"]

def state_command(command, token=None):
    require(command in ("SET_MAIN_STATE MAIN_STATE=UPGRADING", "EXIT_TO_IDLE REQ_FROM_STATE=UPGRADING"), "Unknown maintenance command")
    if token is not None:
        require(command=="SET_MAIN_STATE MAIN_STATE=UPGRADING" and len(token)==32 and all(c in "0123456789abcdef" for c in token), "Invalid reservation receipt")
        command = "\n".join(("RESPOND PREFIX=snorca MSG=begin-"+token,"GET_MACHINE_STATE",command,
                             "GET_MACHINE_STATE","RESPOND PREFIX=snorca MSG=end-"+token))
    url = "http://127.0.0.1:7125/printer/gcode/script"
    request = urllib.request.Request(url, data=json.dumps({"script":command}).encode(), headers={"Content-Type":"application/json"}, method="POST")
    with client.open(request, timeout=8) as response:
        result = response.read(4097)
        require(response.status==200 and len(result)<=4096 and json.loads(result)["result"]=="ok","Printer declined maintenance state")

def reservation_acknowledged(token):
    rows = get(HISTORY_URL)["result"]["gcode_store"]
    messages=[row["message"] for row in rows if row.get("type")=="response"]
    begin="snorca begin-"+token
    end="snorca end-"+token
    if messages.count(begin)!=1 or messages.count(end)!=1:
        return False
    frame=messages[messages.index(begin)+1:messages.index(end)]
    state_rows=[line for line in frame if line.startswith("// Machine State: ") or line.startswith("// Success: Changed main state")]
    return state_rows==["// Machine State: IDLE, Action: IDLE","// Success: Changed main state to UPGRADING","// Machine State: UPGRADING, Action: IDLE"]

def confirm_reservation(token):
    for delay in (0,0.3,0.8):
        time.sleep(delay)
        if reservation_acknowledged(token):
            return True
    return False

def stock_inactive():
    if os.path.lexists("/tmp/.system_upgrade.lock"):
        return False
    for proc in Path("/proc").iterdir():
        if not proc.name.isdecimal():
            continue
        try:
            with (proc/"cmdline").open("rb") as f:
                args=f.read(65536).split(b"\0")
        except (FileNotFoundError,ProcessLookupError):
            continue
        if any(os.path.basename(arg) in (b"systemUpgrade.sh",b"upfileUnpack",b"updateEngine") for arg in args):
            return False
    return True

LOG_HELPER="/home/lava/bin/log_utils.sh"
LOG_DIGEST="4a25fa324ea984c486e0e19392f6082ce0c5c7d116a083d41ee0787f73d3b71b"

def verified_bytes(path,digest):
    fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
    with os.fdopen(fd,"rb") as f:
        require(stat.S_ISREG(os.fstat(f.fileno()).st_mode),"Expected a regular runtime file")
        body=f.read((4<<20)+1)
        require(len(body)<=4<<20 and hashlib.sha256(body).hexdigest()==digest,"Unexpected vendor runtime: "+path)
        return body

@contextlib.contextmanager
def sealed_script(name,body):
    with os.fdopen(os.memfd_create(name,os.MFD_ALLOW_SEALING|os.MFD_CLOEXEC),"w+b") as f:
        f.write(body);f.flush();f.seek(0)
        seals=fcntl.F_SEAL_WRITE|fcntl.F_SEAL_SHRINK|fcntl.F_SEAL_GROW|fcntl.F_SEAL_SEAL
        fcntl.fcntl(f.fileno(),fcntl.F_ADD_SEALS,seals)
        require(fcntl.fcntl(f.fileno(),fcntl.F_GET_SEALS)&seals==seals,"Could not seal vendor runtime")
        require(Path("/proc/self/fd/"+str(f.fileno())).read_bytes()==body,"Descriptor readback failed")
        yield f.fileno()

@contextlib.contextmanager
def frozen_updater():
    stock=verified_bytes(UPDATER,UPDATER_DIGEST)
    helper=verified_bytes(LOG_HELPER,LOG_DIGEST)
    original=b'LOG_UTILS_SCRIPT="/home/lava/bin/log_utils.sh"'
    require(stock.count(original)==1,"Unexpected stock helper binding")
    with sealed_script("snorca-stock-log",helper) as log_fd:
        relocated=stock.replace(original,('LOG_UTILS_SCRIPT="/proc/self/fd/%d"'%log_fd).encode())
        with sealed_script("snorca-stock-updater",relocated) as updater_fd:
            yield updater_fd,log_fd

def verify_print_gate_files(build):
    hashes={
        "2.2.0-paxx12-develop-750ff7f":"efe5a838325b1dd8fac0541837d4f347ae542a46b9fa30e25950a1a9254e9081",
        "2.1.2-paxx12-25":"8e63a052b2e0ba02d111e59658d4a0af237ec9851817687cd6424ded667f7ccc",
        "rolling-9ebad4a":"8e63a052b2e0ba02d111e59658d4a0af237ec9851817687cd6424ded667f7ccc"
    }
    require(build in hashes,"Unknown source firmware")

    for name, expected in (
        (UPDATER, UPDATER_DIGEST),
        ("/home/lava/bin/log_utils.sh","4a25fa324ea984c486e0e19392f6082ce0c5c7d116a083d41ee0787f73d3b71b"),
        ("/home/lava/klipper/klippy/extras/machine_state_manager.py", hashes[build]),
        ("/home/lava/klipper/klippy/extras/virtual_sdcard.py", "38e769f078ee637c3393008e8d0dbb87dc4261ea1f1cd6ae9061fdb23673dc1e"),
    ):
        verified_bytes(name,expected)


def check_thermal(status):
    require(set(status["heaters"]["available_heaters"]) == set(HEATERS), "Unrecognized heater configuration")
    for name in HEATERS:
        item = status[name]
        require(item["target"] == 0 and math.isfinite(item["temperature"]) and 0 <= item["temperature"] <= 50,
                "Wait for cool, inactive heaters")

def check_ready(before):
    current = snapshot()
    for k in ("Serial", "Build", "Profile", "MultiACE", "BootID", "Slot", "Managed"):
        require(current[k] == before[k], "Printer changed during staging")
    check_thermal(get(HEATER_URL)["result"]["status"])
    require(not os.path.lexists("/tmp/.system_upgrade.lock"), "Stock updater is busy")

def stage_and_dispatch(source, staging, receipt, size, digest, verify, dispatch, inactive):
    # Caller holds the printer-wide lock throughout. Recheck during read stalls as well as writes.
    require(not os.path.lexists(receipt), "An upgrade was already dispatched. Verify its result.")
    verify()
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW
    fd = os.open(staging, flags, 0o600)
    identity = os.fstat(fd)
    receipt_identity = None
    dispatched = False
    try:
        h = hashlib.sha256()
        total = 0
        last = time.monotonic()
        deadline = last + 15 * 60
        with os.fdopen(fd, "wb") as out:
            while total < size:
                now = time.monotonic()
                require(now < deadline, "Staging timed out")
                if now-last >= 2:
                    verify()
                    last = time.monotonic()
                if not select.select([source], [], [], 1)[0]:
                    continue
                data = os.read(source.fileno(), min(1 << 20, size-total))
                require(data, "Incomplete firmware transfer")
                out.write(data)
                h.update(data)
                total += len(data)
            out.flush()
            os.fsync(out.fileno())
        require(h.hexdigest() == digest, "Firmware transfer digest mismatch")
        st = os.lstat(staging)
        require(os.path.samestat(st, identity) and stat.S_ISREG(st.st_mode) and st.st_nlink==1 and st.st_size==size, "Staged firmware changed")
        with open(staging, "rb") as staged:
            require(hashlib.file_digest(staged, "sha256").hexdigest() == digest, "Staged firmware readback failed")
        verify()
        # Reserve a durable attempt before spawning stock. Ambiguous dispatch must never retry.
        with os.fdopen(os.open(receipt, flags, 0o600), "w") as marker:
            receipt_identity = os.fstat(marker.fileno())
            marker.write(digest+"\n"); marker.flush(); os.fsync(marker.fileno())
        directory = os.open(os.path.dirname(receipt), os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
        verify()
        dispatch()
        dispatched = True
    finally:
        if not dispatched and inactive():
            if os.path.lexists(staging) and os.path.samestat(os.lstat(staging), identity):
                os.unlink(staging)
            if receipt_identity is not None and os.path.lexists(receipt) and os.path.samestat(os.lstat(receipt), receipt_identity) and not os.path.lexists(staging):
                os.unlink(receipt)
            parent=os.open(os.path.dirname(staging),os.O_RDONLY|os.O_DIRECTORY)
            try:
                os.fsync(parent)
            finally:
                os.close(parent)


def preflight(before):
    verify_print_gate_files(before["Build"])
    with frozen_updater():
        pass  # Check kernel sealing before any preparation.
    check_ready(before)
    require({"RESPOND","GET_MACHINE_STATE","SET_MAIN_STATE","EXIT_TO_IDLE"} <= set(get(HELP_URL)["result"]) and isinstance(get(HISTORY_URL)["result"]["gcode_store"],list),"Printer cannot verify reservation ownership")
    require(machine_state()==0, "Printer maintenance state is busy")
    require(not os.path.lexists("/userdata/web_upgrade.bin") and not os.path.lexists("/userdata/.snorca-firmware-attempt-1721d0f"),"An existing firmware attempt requires attention")
    try:
        fd = os.open("/run/snorca-firmware.lock", os.O_RDONLY | os.O_NOFOLLOW)
    except FileNotFoundError:
        return
    with os.fdopen(fd,"rb") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)

def run_stage(before):
    require(os.geteuid()==0, "Root required")
    require(before["Managed"] is False and
            ((before["Build"]=="2.2.0-paxx12-develop-750ff7f" and before["Profile"]=="extended-multiace" and before["MultiACE"]=="") or
             (before["Build"] in ("rolling-9ebad4a","2.1.2-paxx12-25") and before["Profile"]=="extended-decay71" and before["MultiACE"] in ("1.99+50a9d549","1.99.1+931800f6","2.00+cb9d1305"))), "Unqualified source")
    require(shutil.disk_usage("/userdata").free >= BIN_BYTES*2+(64<<20), "Insufficient staging space")
    verify_print_gate_files(before["Build"])
    fd=os.open("/run/snorca-firmware.lock", os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd,"r+b") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        staging="/userdata/web_upgrade.bin"
        receipt = "/userdata/.snorca-firmware-attempt-1721d0f"
        require(not os.path.lexists(receipt) and not os.path.lexists(staging), "Previous firmware staging or dispatch exists")
        check_ready(before)
        require(machine_state()==0, "Printer maintenance state is busy")
        token=secrets.token_hex(16)
        dispatched = False
        acknowledged = False
        def verify():
            require(machine_state()==6, "Lost printer firmware maintenance state")
            check_ready(before)
        def dispatch():
            nonlocal dispatched
            verify_print_gate_files(before["Build"])
            with frozen_updater() as (updater_fd,log_fd):
                verify()
                subprocess.Popen(["/bin/bash","/proc/self/fd/"+str(updater_fd),"upgrade","all",staging],
                                 cwd="/",stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,
                                 start_new_session=True, pass_fds=(lock.fileno(),updater_fd,log_fd),
                                 env={"PATH":"/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin","LANG":"C","HOME":"/root"})
            dispatched = True
        try:
            state_command("SET_MAIN_STATE MAIN_STATE=UPGRADING", token)
            acknowledged = confirm_reservation(token)
            require(acknowledged,"Printer did not confirm this transaction acquired the idle state")
            stage_and_dispatch(sys.stdin.buffer, staging, receipt, BIN_BYTES, BIN_DIGEST, verify, dispatch, stock_inactive)
        except Exception as exc:
            # A timed-out HTTP acknowledgement can still correspond to an executed G-code script.
            # Release only if its independently returned success token proves ownership.
            if not acknowledged:
                for delay in (0,0.3,0.8):
                    time.sleep(delay)
                    if reservation_acknowledged(token):
                        acknowledged=True
                        break
            if acknowledged and not dispatched and not os.path.lexists(receipt) and not os.path.lexists(staging) and stock_inactive():
                if machine_state()==6:
                    state_command("EXIT_TO_IDLE REQ_FROM_STATE=UPGRADING")
                if machine_state()==0:
                    print(json.dumps({"result":"aborted-before-dispatch","reason":str(exc)[:220]}),flush=True)
                    return
            raise

def preparation_lease(before):
    """Keep the stock print reservation across exactly one preparation action."""
    verify_print_gate_files(before["Build"])
    fd=os.open("/run/snorca-firmware.lock", os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW,0o600)
    with os.fdopen(fd,"r+b") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        check_ready(before)
        require(machine_state()==0 and stock_inactive(), "Another printer operation is in progress")
        token=secrets.token_hex(16)
        confirmed=False
        keep=False
        try:
            state_command("SET_MAIN_STATE MAIN_STATE=UPGRADING",token)
            confirmed=confirm_reservation(token)
            require(confirmed,"This transaction did not acquire the idle printer state")
            require(machine_state()==6,"Reservation refused")
            check_ready(before)
            print("RESERVED",flush=True)
            keep=True
            require(select.select([sys.stdin.buffer],[],[],360)[0], "Preparation timed out")
            message=sys.stdin.buffer.readline(32)
            if message==b"release\n":
                keep=False
            elif message==b"reboot\n":
                print("HELD",flush=True)
                return
            else:
                raise ValueError("Verify the printer before resuming this preparation")
        finally:
            if not keep:
                if not confirmed:
                    for delay in (0,0.3,0.8):
                        time.sleep(delay)
                        if reservation_acknowledged(token):
                            confirmed=True
                            break
                if confirmed and stock_inactive() and machine_state()==6:
                    state_command("EXIT_TO_IDLE REQ_FROM_STATE=UPGRADING")
                    require(machine_state()==0,"Could not verify transaction release")
        print("RELEASED",flush=True)
