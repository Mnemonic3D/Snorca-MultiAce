"""Exercise the stage and dispatch path with private files and a recording dispatcher."""
import hashlib
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

payload = Path(__file__).resolve().parents[1] / "src/payload"
stage = {"__name__": "test_firmware_stage"}
for file in ("firmware-probe.py", "firmware-stage.py"):
    exec(compile((payload/file).read_bytes(), file, "exec"), stage)

class FirmwareStage(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root=Path(temp.name)
        self.staged=root/"web_upgrade.bin"
        self.receipt=root/"attempt"
        self.body=b"verified fixture image"
        self.sha=hashlib.sha256(self.body).hexdigest()
        self.dispatched=0

    def run_stage(self, *, body=None, verify=lambda:None):
        def dispatch():
            self.assertEqual(self.staged.read_bytes(),self.body)
            self.assertEqual(self.receipt.read_text(),self.sha+"\n")
            self.dispatched+=1
        with tempfile.TemporaryFile() as src:
            src.write(self.body if body is None else body)
            src.seek(0)
            stage["stage_and_dispatch"](src,self.staged,self.receipt,len(self.body),self.sha,verify,dispatch,lambda:True)

    def test_exactly_once(self):
        self.run_stage()
        self.staged.unlink()
        with self.assertRaises(ValueError): self.run_stage()
        self.assertEqual(self.dispatched,1)

    def test_bad_hash_short_input_preexisting_image(self):
        for bad in (b"",b"x"*len(self.body)):
            with self.assertRaises(ValueError): self.run_stage(body=bad)
            self.assertFalse(self.staged.exists());self.assertFalse(self.receipt.exists())
        self.staged.write_bytes(b"other installer")
        with self.assertRaises(FileExistsError):self.run_stage()
        self.assertEqual(self.staged.read_bytes(),b"other installer")
        self.assertEqual(self.dispatched,0)

    def test_final_guard_before_dispatch(self):
        calls=0
        def verify():
            nonlocal calls
            calls+=1
            if calls==3: raise ValueError("heater changed")
        with self.assertRaisesRegex(ValueError,"heater"):self.run_stage(verify=verify)
        self.assertEqual(self.dispatched,0)
        self.assertFalse(self.receipt.exists())

    def test_poll_rejects_change_during_staging(self):
        with mock.patch.object(stage["time"],"monotonic", side_effect=[0,3]), self.assertRaisesRegex(ValueError,"queue"):
            count=0
            def verify():
                nonlocal count
                count+=1
                if count==2: raise ValueError("queue changed")
            self.run_stage(verify=verify)
        self.assertFalse(self.staged.exists());self.assertFalse(self.receipt.exists())

    def test_spawn_failure_leaves_no_dispatch_artifacts(self):
        with tempfile.TemporaryFile() as source:
            source.write(self.body);source.seek(0)
            with self.assertRaises(OSError):
                stage["stage_and_dispatch"](source,self.staged,self.receipt,len(self.body),self.sha,lambda:None,
                                            mock.Mock(side_effect=OSError("stock could not spawn")),lambda:True)
        self.assertFalse(self.receipt.exists());self.assertFalse(self.staged.exists())

    def test_uncertain_stock_state_preserves_evidence(self):
        with tempfile.TemporaryFile() as source:
            source.write(self.body);source.seek(0)
            with self.assertRaises(OSError):
                stage["stage_and_dispatch"](source,self.staged,self.receipt,len(self.body),self.sha,lambda:None,
                                            mock.Mock(side_effect=OSError("indeterminate")),lambda:False)
        self.assertEqual(self.receipt.read_text().strip(),self.sha)
        self.assertEqual(self.staged.read_bytes(),self.body)

    def test_first_ack_lost_releases_only_owned_reservation(self):
        before={"Build":"2.2.0-paxx12-develop-750ff7f","Managed":False,"Profile":"extended-multiace","MultiACE":""}
        with tempfile.TemporaryFile() as lock:
            fd=os.dup(lock.fileno())
            state=[0]
            def command(script,token=None):
                if script.startswith("SET_MAIN"):
                    state[0]=6
                    raise OSError("reply lost")
                self.assertEqual(script,"EXIT_TO_IDLE REQ_FROM_STATE=UPGRADING")
                state[0]=0
            with mock.patch.dict(stage,check_ready=lambda *_:None,verify_print_gate_files=lambda *_:None,
                                 stock_inactive=lambda:True,machine_state=lambda:state[0],state_command=command,
                                 reservation_acknowledged=lambda token:True), mock.patch.object(stage["shutil"],"disk_usage",return_value=type("Usage",(),{"free":2**40})),mock.patch.object(os,"geteuid",return_value=0),mock.patch.object(os,"open",return_value=fd),mock.patch.object(os.path,"lexists",return_value=False):
                stage["run_stage"](before)
            self.assertEqual(state,[0])

    def test_rotation_nonce_proves_transition_in_same_batch(self):
        token="0"*32
        expected=["snorca begin-"+token,"// Machine State: IDLE, Action: IDLE","// Success: Changed main state to UPGRADING","// Machine State: UPGRADING, Action: IDLE","snorca end-"+token]
        rows=[{"type":"response","message":line} for line in expected]
        with mock.patch.dict(stage,get=lambda _:{"result":{"gcode_store":rows}}):
            self.assertTrue(stage["reservation_acknowledged"](token))
            rows[1]["message"]="// Machine State: UPGRADING, Action: IDLE"
            self.assertFalse(stage["reservation_acknowledged"](token))
            rows[1]["type"]="command"
            self.assertFalse(stage["reservation_acknowledged"](token))

    def test_frozen_dispatch_cannot_follow_replaced_scripts(self):
        root=self.staged.parent
        stock=root/"systemUpgrade.sh"
        log=root/"log_utils.sh"
        body=b'LOG_UTILS_SCRIPT="/home/lava/bin/log_utils.sh"\nsource "$LOG_UTILS_SCRIPT"\nfixture_output\n'
        helper=b'fixture_output() { echo original; }\n'
        stock.write_bytes(body);log.write_bytes(helper)
        with mock.patch.dict(stage,UPDATER=str(stock),UPDATER_DIGEST=hashlib.sha256(body).hexdigest(),LOG_HELPER=str(log),LOG_DIGEST=hashlib.sha256(helper).hexdigest()):
            with stage["frozen_updater"]() as (stock_fd,log_fd):
                stock.write_text("echo replaced");log.write_text("echo replaced")
                with self.assertRaises(PermissionError):os.pwrite(stock_fd,b"X",0)
                result=stage["subprocess"].check_output(["/bin/bash","/proc/self/fd/"+str(stock_fd)],pass_fds=(stock_fd,log_fd))
                self.assertEqual(result,b"original\n")
            with self.assertRaises(ValueError):
                with stage["frozen_updater"]():
                    self.fail("accepted changed updater")

    def test_preparation_lease_release_and_reboot(self):
        for instruction,expected in ((b"release\n",0),(b"reboot\n",6),(b"",6)):
            with self.subTest(instruction=instruction),tempfile.TemporaryFile() as lock,tempfile.TemporaryFile() as pipe:
                pipe.write(instruction);pipe.seek(0)
                state=[0]
                def command(script,token=None):
                    state[0]=6 if script.startswith("SET_MAIN") else 0
                with mock.patch.dict(stage,verify_print_gate_files=lambda *_:None,check_ready=lambda *_:None,
                        stock_inactive=lambda:True,machine_state=lambda:state[0],state_command=command,
                        reservation_acknowledged=lambda _:True,sys=type("System",(),{"stdin":type("Pipe",(),{"buffer":pipe})})),mock.patch.object(os,"open",return_value=os.dup(lock.fileno())):
                    if instruction:
                        stage["preparation_lease"]({"Build":"fixture"})
                    else:
                        with self.assertRaises(ValueError):stage["preparation_lease"]({"Build":"fixture"})
                self.assertEqual(state[0],expected)

    def test_thermal_limits(self):
        status={name:{"temperature":25.0,"target":0.0} for name in stage["HEATERS"]}
        status["heaters"]={"available_heaters":list(stage["HEATERS"])}
        stage["check_thermal"](status)
        for changes in ({"target":1},{"temperature":95},{"temperature":float("nan")}):
            with self.subTest(changes=changes):
                status["heater_bed"]={"temperature":25.0,"target":0.0,**changes}
                with self.assertRaises(ValueError):stage["check_thermal"](status)

if __name__=="__main__":unittest.main()
