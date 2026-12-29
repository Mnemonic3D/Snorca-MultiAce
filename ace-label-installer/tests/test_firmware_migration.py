"""Offline migration regression using released RC1 fixtures and unpacked firmware."""
import importlib.util, json, os, pathlib, shutil, sys, types, unittest
from unittest.mock import patch
P=pathlib.Path
src=P(__file__).resolve().parents[1]/'src'/'payload'
old=P(os.environ['SNORCA_MANAGED_FIXTURE_TEST']).resolve()
sys.path.insert(0,str(old.parent.parent/'src'/'payload'))
spec=importlib.util.spec_from_file_location('rc1_qa',old)
legacy=importlib.util.module_from_spec(spec)
spec.loader.exec_module(legacy)
app=types.ModuleType('managed_migration')
exec((src/'managed19_restore.py').read_text()+(src/'firmware-slot.py').read_text()+(src/'firmware-migration.py').read_text(),app.__dict__)
profile=json.loads((src/'managed19_restore.json').read_text())

class MigrationTests(unittest.TestCase):
    def setUp(self):
        self.f=legacy.Fixture()
        self.addCleanup(self.f.close)
        f=self.f
        root=legacy.D/'root'
        provider=legacy.D/'provider'/'multiace-2.00'
        for r in profile['platform_hashes']:
            f.file(r,(root/r.lstrip('/')).read_bytes())
        for p in provider.rglob('*'):
            if p.is_file():
                f.file(app.PROVIDER+'/'+p.relative_to(provider).as_posix(),p.read_bytes())
        f.file(app.PROVIDER+'/web/backend/vendor/.paxx-dependencies-ready','multiACE web dependencies installed\n')
        f.file(app.STATE+'/ace.cfg','unchanged user config')
        inc=f.p(app.STATE+'/klipper/multiace.cfg')
        inc.parent.mkdir(parents=True,exist_ok=True);inc.symlink_to('../ace.cfg')
        self.t=app.Target(f.root,profile,state_reader=f.state,reboot=f.reboot)
        self.queue=[]
        self.isprinting=False
        self.serial='fixture-U1'
        self.s=dict(Build=app.BUILD,Profile=app.PROFILE,Slot='B',Serial=self.serial,Managed=True,MultiACE='2.00+fc2142e0',BootID=self.t.boot())
        def api(path,port=80):
            if path=='/machine/system_info':
                return {'result':{'system_info':{'product_info':{'serial_number':self.serial,'machine_type':'Snapmaker U1'}}}}
            if path=='/firmware-config/api/status':
                return {'version':{'items':[{'label':k,'value':v} for k,v in (('Version',app.BUILD),('Profile',app.PROFILE),('Active Firmware','B'))]}}
            if path=='/server/job_queue/status':return {'result':{'queued_jobs':self.queue}}
            if path.startswith('/printer/objects/query?print_stats'):
                return {'result':{'status':dict(print_stats={'state':'printing' if self.isprinting else 'complete'},virtual_sdcard={'is_active':False},idle_timeout={'state':'Idle'},**{h:{'target':0} for h in ['heater_bed','extruder','extruder1','extruder2','extruder3']})}}
            if path=='/printer/info':return {'result':{'state':'ready'}}
            if path=='/printer/gcode/help':return {'result':{}}
            raise AssertionError(path)
        self.addCleanup(patch.stopall)
        patch.object(app,'request',side_effect=api).start()
        patch.object(app,'proven_running_slot',return_value='B').start()
        patch.object(app.os,'geteuid',return_value=os.getuid()).start()
    def install(self):
        self.f.target.prepare(False);self.f.target.apply_and_reboot()
        self.f.target.verify_activation()
        self.s['BootID']=self.t.boot()
    def check(self):
        return app.inspect_source(self.t,self.s)
    @unittest.skipUnless(os.getenv("SNORCA_VENDOR_WHEEL_FIXTURES"),"publisher wheel fixtures required")
    def test_exact_fastapi_dependency_ownership(self):
        import base64,csv,hashlib,zipfile
        vendor=self.t.path(app.PROVIDER)/"web/backend/vendor"
        fixtures=P(os.environ["SNORCA_VENDOR_WHEEL_FIXTURES"])
        for dist,version,wheel_sha in (
            ("fastapi","0.168.5","2abdef5085a70245d5e87ba742ef791abf14417879a9cd4471192712b967df64"),
            ("opentelemetry_api","1.46.2","fabde235081afc2c5a5203d5df75e15297720295c423a6258ac729b60d6ac15e"),
        ):
            wheel=fixtures/(dist+"-"+version+"-py3-none-any.whl")
            self.assertEqual(hashlib.sha256(wheel.read_bytes()).hexdigest(),wheel_sha)
            with zipfile.ZipFile(wheel) as archive: archive.extractall(vendor)
            meta=vendor/(dist+"-"+version+".dist-info")
            installer=meta/"INSTALLER";installer.write_bytes(b"pip\n")
            rec=meta/"RECORD";rows=list(csv.reader(rec.read_text().splitlines()))
            rows.append([meta.name+"/INSTALLER","sha256="+base64.urlsafe_b64encode(hashlib.sha256(installer.read_bytes()).digest()).decode().rstrip("="),"4"])
            with rec.open("w",newline="") as writer:csv.writer(writer).writerows(sorted(rows))
        self.assertEqual(self.check(),"disable")
        original=rec.read_bytes()
        for row in ("opentelemetry/sdk/custom.py,,\n","opentelemetry/exporter/custom.py,,\n"):
            rec.write_bytes(original+row.encode())
            with self.assertRaisesRegex(RuntimeError,"file list"):self.check()
        rec.write_bytes(original)
        pkg=vendor/"opentelemetry"/"trace"/"__init__.py";contents=pkg.read_bytes()
        pkg.write_bytes(contents+b"\n")
        with self.assertRaisesRegex(RuntimeError,"Modified"):self.check()
        pkg.write_bytes(contents)
        (meta/"METADATA").write_bytes((meta/"METADATA").read_bytes()+b"\n")
        with self.assertRaisesRegex(RuntimeError,"metadata"):self.check()
        meta.rename(vendor/"opentelemetry_api-1.46.3.dist-info")
        with self.assertRaisesRegex(RuntimeError,"version"):self.check()
    def test_installed_uvloop_distribution_requires_valid_record(self):
        import base64,hashlib
        vendor=self.t.path(app.PROVIDER)/"web/backend/vendor"
        meta=vendor/"uvloop-0.24.0.dist-info"
        meta.mkdir(parents=True)
        payload=vendor/"uvloop"/"example.py"
        payload.parent.mkdir(exist_ok=True)
        payload.write_bytes(b"fixture")
        digest=base64.urlsafe_b64encode(hashlib.sha256(b"fixture").digest()).decode().rstrip("=")
        (meta/"RECORD").write_text("uvloop/example.py,sha256="+digest+",7\n"+meta.name+"/RECORD,,\n")
        self.assertEqual(self.check(),"disable")
        payload.write_bytes(b"changed")
        with self.assertRaises(RuntimeError): self.check()
        (meta/"RECORD").write_text("../escape,sha256="+digest+",7\n")
        with self.assertRaises(RuntimeError): self.check()
        meta.rename(vendor/"other-0.24.0.dist-info")
        with self.assertRaisesRegex(RuntimeError,"Unrecognized installed Python distribution"): self.check()
    def test_restore_reboot_verified_original_and_disable(self):
        self.install()
        self.assertEqual(self.check(),'restore')
        self.t.prepare(True)
        self.assertEqual(self.check(),'restore-reboot')
        self.t.apply_and_reboot()
        with self.assertRaisesRegex(RuntimeError,'changed'):self.check()
        self.s['BootID']=self.t.boot()
        self.assertEqual(self.check(),'disable')
        self.t.verify_activation()
        self.assertEqual(self.t.journal()['phase'],'verified-restore')
        self.assertEqual(self.f.p(app.STATE+'/ace.cfg').read_text(),'unchanged user config')
    def test_disable_dispatch_requires_exact_supported_route_and_success_stream(self):
        import io,contextlib
        responses=[b'ERROR: Command completed with exit code 1',b'SUCCESS: Setting updated successfully\n']
        for i,body in enumerate(responses):
            class Opener:
                def open(inner, request, timeout):
                    self.assertEqual(request.full_url,'http://127.0.0.1/firmware-config/api/settings/ace/none')
                    self.assertEqual(request.method,'POST')
                    result=io.BytesIO(body);result.status=200
                    return contextlib.closing(result)
            args={'Action':'disable','Snapshot':self.s,'Bundle':profile}
            with patch.object(app,'Target',return_value=self.t),patch.object(app.urllib.request,'build_opener',return_value=Opener()):
                if i==0:
                    with self.assertRaisesRegex(RuntimeError,'did not confirm'):app.migrate(args)
                else:
                    self.assertEqual(app.migrate(args),'reboot')
            self.assertEqual(self.check(),'disable')  # a successful HTTP stream is only a dispatch

    def test_plain_original_provider_eligible(self):
        self.assertEqual(self.check(),'disable')
    def test_no_modified_sibling_unknown_or_symlink(self):
        for variant in ('sibling','foreign','link'):
            with self.subTest(variant=variant):
                path=self.f.p(app.PROVIDER + ('/../multiace-unknown' if variant=='sibling' else '/my-file'))
                if variant=='link':path.symlink_to('VERSION')
                else:path.write_text('foreign')
                with self.assertRaises(RuntimeError):self.check()
                self.assertTrue(os.path.lexists(path))
                path.unlink()
    def test_user_dependency_and_unrecognized_mount_refused(self):
        pkg=self.f.p(app.PROVIDER)
        (pkg/'web/backend/vendor/extra.py').write_text('user data')
        with self.assertRaisesRegex(RuntimeError,'Unrecognized'):self.check()
        (pkg/'web/backend/vendor/extra.py').unlink()
        path=self.f.p('/proc/self/mountinfo')
        with path.open('a') as f:f.write('\n9 1 0:3 / '+app.PROVIDER+'/web ro - ext4 /dev/mock ro\n')
        with self.assertRaisesRegex(RuntimeError,'nested mount'):self.check()
    def test_wrong_source_print_queue_boot_serial(self):
        for field,value in [('Serial','other'),('Build','2.1.2'),('BootID','different')]:
            old=self.s[field];self.s[field]=value
            with self.assertRaises(RuntimeError):self.check()
            self.s[field]=old
        self.queue=['test']
        with self.assertRaisesRegex(RuntimeError,'queued'):self.check()
        self.queue=[];self.isprinting=True
        with self.assertRaisesRegex(RuntimeError,'idle'):self.check()
    def test_broken_backup_blocks_restore(self):
        self.install()
        j=self.t.journal(); backup=self.t.j/next(iter(j['originals'].values()))['file'];backup.write_bytes(b'damaged')
        with self.assertRaisesRegex(RuntimeError,'Backup checksum'):self.check()
    def test_foreign_record_cannot_claim_telemetry_paths(self):
        vendor=self.t.path(app.PROVIDER)/"web/backend/vendor"
        meta=vendor/"uvloop-0.24.0.dist-info"
        meta.mkdir(parents=True)
        for rel in ("./opentelemetry/sdk/file.py","opentelemetry//exporter/new.py","opentelemetry",
                    "./opentelemetry_api-1.46.2.dist-info//extra","./opentelemetry_sdk-1.0.dist-info/RECORD",
                    "opentelemetry-exporter-otlp-1.0.dist-info/evil","opentelemetry.sdk.egg-info/extra"):
            with self.subTest(path=rel):
                (meta/"RECORD").write_text(rel+",,\n")
                with self.assertRaisesRegex(RuntimeError,"Unverified OpenTelemetry namespace owner"): self.check()

    def guarded_restore_fixture(self, drift=None):
        import copy,hashlib,os
        fixtures=legacy.D/"current-guard-qa"
        harness=fixtures/"test_guard.py"
        self.assertEqual(hashlib.sha256(harness.read_bytes()).hexdigest(),"2e5aa7cbd8a7bba7721f037abb10e49ae1b7fbb50a555c53022eb2309ab4ab3c")
        namespace={"__file__":str(harness)}
        exec(harness.read_text().split("def token(a):")[0],namespace)
        prof=fixtures/"v2.00-paxx-750ff7f-managed-combined-companion"
        self.assertEqual(hashlib.sha256((prof/"ace.py").read_bytes()).hexdigest(),profile["files"][app.PROVIDER+"/klipper/extras/ace.py"]["patched"])
        printer,_,sd,machine,ace=namespace["make"](prof)
        machine.transition_rules["UPGRADING"]={"IDLE"}
        mode=ace._ace_mode
        routing=dict(mode=mode,device_count=len(ace._ace_devices),
                     loaded=[bool(printer.objects["filament_motion_sensor e%d_filament"%n].runout_buttun_state) for n in range(4)])
        for name,data in (("head_source",ace._head_source),("head_ace",ace.head_ace),("head_feeder",ace.head_feeder),("head_manual",ace.head_manual)):
            routing[name]={str(n):data.get(n) for n in range(4)}
        self.f.snap=copy.deepcopy(routing);self.install()
        # A user may legitimately change filament after the installation journal was verified.
        original_journal=self.t.journal()
        original_journal["routing"]["loaded"][0]=not routing["loaded"][0]
        self.t.save(original_journal)
        bound_before={name:self.t.path(name).stat().st_ino for name in app.ACTIVE.values()}
        if drift=="postprepare":
            original_prepare=self.t.prepare
            def fail_after_prepare(flag):
                original_prepare(flag)
                raise RuntimeError("injected after prepare")
            self.t.prepare=fail_after_prepare
        if drift=="write":
            def fail_first_write(_):
                raise RuntimeError("injected after first write")
            self.t.fault=fail_first_write
        before_reboots=self.f.reboots
        web=dict(ace_status="ready",printer_state="idle",mode=mode,device_count=routing["device_count"],
                 calibration={"state":"idle"},bg_swap={"busy":[]},swap_in_progress=False,locate_busy=False,
                 unload_all_active=False,units_restart_needed=False)
        generations=[]
        prior=app.request.side_effect
        def request(path,port=80):
            if path.startswith("/printer/objects/query?ace&"):
                touch=ace._snorca_bay_status();generations.append((machine.main_state,touch["generation"]))
                raw=copy.deepcopy(routing);raw.pop("loaded")
                if drift=="route" and machine.main_state=="UPGRADING":raw["head_ace"]["0"]=99
                raw.update(status="ready",head_loading=dict.fromkeys("0123",False),snorca_touch=touch)
                epoch=("b" if drift=="epoch" and machine.main_state=="UPGRADING" else "a")*32
                return {"result":{"status":dict(ace=raw,print_stats={"state":"standby","snorca_job_guard_epoch":epoch},
                    idle_timeout={"state":"Idle"},**{h:{"target":0} for h in ("extruder","extruder1","extruder2","extruder3","heater_bed")},
                    **{"filament_motion_sensor e%d_filament"%n:{"filament_detected":v} for n,v in enumerate(routing["loaded"])})}}
            if path=="/multiace/api/state":return web
            if path=="/api/version":return {"web":"2.00+fc2142e0"}
            if path=="/api/health":return {"status":"ok"}
            if path=="/printer/info":return {"result":{"state":"ready","software_version":app.BUILD}}
            if path=="/printer/gcode/help":return {"result":dict.fromkeys(["SNORCA_CHECK_PA_HEADS","SNORCA_CALIBRATE_LOADED_TOOL","SNORCA_START_JOB","SNORCA_CANCEL_JOB_IF_CURRENT","SNO_TOUCH_BAY"])}
            if path=="/openapi.json":return {"components":{"schemas":{"_PreflightPrint":{"properties":{"flow_cal_heads":{}}}}},"paths":{"/api/preflight/gzip-v1":{}}}
            if path=="/api/snorca/pa-version":return {"revision":1 if drift=="markers" and machine.main_state=="UPGRADING" else 2}
            return prior(path,port)
        app.request.side_effect=request
        self.t.state_reader=app.read_state
        env={"__name__":"guarded_fixture"}
        for file in ("firmware-slot.py","firmware-probe.py","firmware-heaters.py","firmware-stage.py"):exec((src/file).read_text(),env)
        nonce=[]
        def command(cmd,token=None):
            if cmd.startswith("SET_MAIN"):
                machine.change_state("UPGRADING");nonce.append(token)
            else:machine.main_state="IDLE"
        def held(token):return nonce==[token] and drift!="nonce"
        env.update(managed_adapter={**app.__dict__,"Target":lambda *_:self.t},restore_manifest=profile,
                   machine_state=lambda:6 if machine.main_state=="UPGRADING" else 0,state_command=command,
                   get=lambda _path:{"result":{"status":{"machine_state_manager":{"main_state":6 if machine.main_state=="UPGRADING" else 0,"action_code":0,"maintenance_mode":False}}}},
                   confirm_reservation=held,reservation_acknowledged=held,stock_inactive=lambda:True,
                   check_ready=lambda b:self.assertEqual(self.t.boot(),b["BootID"]),check_reservation_capabilities=lambda:None,
                   pa2_restore_gate=lambda _:env["PA2_GATE"],verify_print_gate_files=lambda *_:None)
        real_open=os.open
        def open_fixture(path,*args,**kwargs):
            if path=="/run/snorca-firmware.lock":path=self.f.p(path)
            return real_open(path,*args,**kwargs)
        initial=self.f.file_state()
        with patch.object(os,"open",side_effect=open_fixture):
            if drift:
                with self.assertRaises((ValueError,RuntimeError)):env["guarded_managed_restore"](self.s)
                self.assertEqual(self.f.reboots,before_reboots);self.assertEqual(self.f.file_state(),initial)
                if drift in ("write","postprepare"):
                    self.assertEqual(machine.main_state,"IDLE")
                    self.assertEqual(self.t.journal(),original_journal)
                    self.assertEqual(bound_before,{name:self.t.path(name).stat().st_ino for name in app.ACTIVE.values()})

            else:
                env["guarded_managed_restore"](self.s)
                self.assertEqual(self.f.reboots,before_reboots+1)
                self.assertEqual(set(self.t.verify_disk().values()),{"original"})
                self.assertEqual(self.t.journal()["phase"],"committed-restore")
        self.assertTrue(any(state=="IDLE" and isinstance(value,str) and len(value)==64 for state,value in generations))
        if drift!="nonce":self.assertIn(("UPGRADING",None),generations)

    def test_owned_restore_with_real_pa2_guard(self):self.guarded_restore_fixture()
    def test_owned_restore_rejects_routing_drift(self):self.guarded_restore_fixture("route")
    def test_owned_restore_rejects_epoch_drift(self):self.guarded_restore_fixture("epoch")
    def test_owned_restore_rejects_missing_runtime_marker(self):self.guarded_restore_fixture("markers")
    def test_owned_restore_recovers_prepared_failure(self):self.guarded_restore_fixture("postprepare")
    def test_owned_restore_recovers_rolled_back_write(self):self.guarded_restore_fixture("write")
    def test_owned_restore_rejects_unverified_acquisition(self):self.guarded_restore_fixture("nonce")

    def test_interrupted_restore_with_original_admission_pair(self):
        self.install()
        self.t.prepare(True)
        journal=self.t.journal()
        journal["phase"]="applying-restore"
        self.t.save(journal)
        gates=["/home/lava/klipper/klippy/extras/"+name+".py" for name in ("machine_state_manager","virtual_sdcard")]
        for path in gates:
            with self.assertRaisesRegex(RuntimeError,"both original"):self.check()
            original=self.t.j/journal["originals"][path]["file"]
            self.t.path(path).write_bytes(original.read_bytes())
        self.assertEqual(self.check(),"resume-restore")
        with patch.object(app,"Target",return_value=self.t):
            self.assertEqual(app.migrate({"Action":"restore","Snapshot":self.s,"Bundle":profile}),"reboot")
        self.s["BootID"]=self.t.boot()
        self.t.verify_activation()
        self.assertEqual(self.check(),"disable")
    def test_partial_restore_rolls_back(self):
        self.install();before=self.f.file_state()
        self.t.prepare(True)
        def fail(_):raise ValueError('injected failure')
        self.t.fault=fail
        with self.assertRaisesRegex(ValueError,'injected'):self.t.apply_and_reboot()
        self.assertEqual(before,self.f.file_state())
        self.assertEqual(self.check(),'restore-reboot')
    def test_disabled_source_requires_all_removal_proofs(self):
        self.install();self.t.prepare(True);self.t.apply_and_reboot();self.t.verify_activation()
        s=self.s;s.update(Managed=False,MultiACE='',BootID=self.t.boot())
        self.f.file(app.STATE+'/extended2.cfg','[components]\nace=none\n')
        with self.assertRaisesRegex(RuntimeError,'removal'):self.check()
        self.f.p(app.STATE+'/multiace/.multiace-managed').unlink()
        self.f.p(app.STATE+'/klipper/multiace.cfg').unlink()
        shutil.rmtree(self.f.p(app.PROVIDER).parent)
        with self.assertRaisesRegex(RuntimeError,'still mounted'):self.check()
        self.f.file('/proc/self/mountinfo','1 0 0:1 / / rw - overlay overlay rw\n')
        stock=profile['stock_fallback']['path']
        path=self.f.p('/'+stock);path.unlink();self.f.file('/'+stock,self.f.p('/overlay/'+stock).read_bytes())
        with patch.object(app.socket,'create_connection',side_effect=ConnectionRefusedError()):
            self.assertEqual(self.check(),'disabled')

if __name__=='__main__':unittest.main()
