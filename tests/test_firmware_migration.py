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
exec((src/'managed19_restore.py').read_text()+(src/'firmware-migration.py').read_text(),app.__dict__)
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
        patch.object(app.os,'geteuid',return_value=os.getuid()).start()
    def install(self):
        self.f.target.prepare(False);self.f.target.apply_and_reboot()
        self.f.target.verify_activation()
        self.s['BootID']=self.t.boot()
    def check(self):
        return app.inspect_source(self.t,self.s)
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
