"""Snorca Patch Installer 19 RC1, exact managed PAXX release only.
No configuration, firmware flash, sensor override, heater or motion commands.
The remote entry point uses this printer's fixed root, never caller-supplied paths.
"""
import base64, configparser, contextlib, fcntl, hashlib, json, os, pathlib, re, stat, subprocess, sys, tempfile, urllib.request
P = pathlib.Path
BUILD = '2.2.0-paxx12-develop-750ff7f'
PROFILE = 'extended-multiace'
PROVIDER = '/oem/apps/multiace/multiace-2.00'
BACKUP = '/oem/.snorca-patch-backups/19-rc1-managed'
LOCK = '/run/snorca-19-rc1.lock'
# Exact stock 750ff7f squashfs declares /home/lava/printer_data ->
# /oem/printer_data. Read the canonical persistent tree only after checking
# this literal alias; no general symlink relaxation for any file/path.
PRINTER_DATA_ALIAS = '/home/lava/printer_data'
PRINTER_DATA_ROOT = '/oem/printer_data'
STATE = PRINTER_DATA_ROOT+'/config/extended'
ACTIVE = {
 '/home/lava/klipper/klippy/extras/ace.py': PROVIDER+'/klipper/extras/ace.py',
 '/home/lava/klipper/klippy/kinematics/extruder.py': PROVIDER+'/klipper/kinematics/extruder_ace.py',
 '/home/lava/klipper/klippy/kinematics/extruder_ace.py': PROVIDER+'/klipper/kinematics/extruder_ace.py',
}
TOUCH = 'guarded ACE controller (touchscreen UI separate)'
FILES_LIMIT = 4*1024*1024

def require(ok, reason):
    if not ok: raise RuntimeError(reason)

def sha(data): return hashlib.sha256(data).hexdigest()

def regular(p):
    require(p.exists() and not p.is_symlink() and p.is_file(), 'Missing or unsafe regular file: '+str(p))
    for q in p.parents:
        require(not q.is_symlink(), 'Unsafe directory link: '+str(q))
    require(p.stat().st_size <= FILES_LIMIT or p.name=='gui', 'Unexpected file size: '+str(p))
    return p

def read(p): return regular(p).read_bytes()

def fsyncdir(p):
    fd=os.open(p,os.O_RDONLY|os.O_DIRECTORY)
    try: os.fsync(fd)
    finally: os.close(fd)

def write_atomic(p, data, metadata=None):
    require(p.parent.is_dir() and not p.parent.is_symlink(), 'Missing transaction directory')
    with tempfile.NamedTemporaryFile(dir=p.parent, prefix='.snorca19-',delete=False) as f:
        temp=P(f.name)
        try:
            if metadata:
                mode,uid,gid=metadata
                os.fchown(f.fileno(),uid,gid); os.fchmod(f.fileno(),mode)
            else: os.fchmod(f.fileno(),0o600)
            f.write(data);f.flush();os.fsync(f.fileno())
            os.replace(temp,p);fsyncdir(p.parent)
        finally:
            if temp.exists(): temp.unlink()

def file_metadata(p):
    s=regular(p).stat()
    return [stat.S_IMODE(s.st_mode),s.st_uid,s.st_gid]

class NoLocalRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None

def request(path, port=80):
    require(port in (80,7125,7126) and path.startswith('/') and not path.startswith('//'), 'Unexpected local API')
    url='http://127.0.0.1:'+str(port)+path
    with urllib.request.build_opener(urllib.request.ProxyHandler({}), NoLocalRedirect()).open(url,timeout=4) as r:
        require(r.status==200,"Unexpected local API status")
        data=r.read(1024*1024+1)
    require(len(data)<=1024*1024,'Local API response too large')
    return json.loads(data)

def read_state(allow_ready=False, *, capture=None, leased=None):
    sensors=['filament_motion_sensor e%d_filament'%n for n in range(4)]
    heaters=['heater_bed','extruder','extruder1','extruder2','extruder3']
    q='&'.join(['ace','print_stats','idle_timeout']+heaters+sensors).replace(' ','%20')
    s=request('/printer/objects/query?'+q)['result']['status']
    web=request('/multiace/api/state')
    idle=s['idle_timeout']['state']=='Idle'
    require(s['print_stats']['state'] in ('standby','complete','cancelled') and (idle or (allow_ready and s['idle_timeout']['state']=='Ready')),'Printer is not idle')
    require(all(s[k].get('target')==0 for k in heaters),'Heaters must have zero targets')
    a=s['ace']
    require(a['status']=='ready' and web['ace_status']=='ready' and web['printer_state'] in ('idle','standby','complete','ready','cancelled'),'ACE is not ready')
    require(all(web.get(k) is False for k in ('swap_in_progress','locate_busy','unload_all_active','units_restart_needed')),'ACE operation active or unknown')
    require(web['calibration']['state']=='idle' and web['bg_swap']['busy']==[] and set(a['head_loading'])=={'0','1','2','3'} and all(v is False for v in a['head_loading'].values()),'ACE is busy')
    loaded=[s[k]['filament_detected'] for k in sensors]
    require(all(type(v) is bool for v in loaded),'Filament sensor state unknown')
    require(a['mode'] in ('normal','head','multi') and a['mode']==web['mode'] and a['device_count']==web['device_count'] and type(a['device_count']) is int and 1<=a['device_count']<=4,'Managed ACE mode/device count unavailable')
    snapshot={'mode':a['mode'],'device_count':a['device_count'],'loaded':loaded}
    for k in ('head_source','head_ace','head_feeder','head_manual'):
        require(isinstance(a[k],dict) and set(a[k])=={'0','1','2','3'},'Head routing state unavailable: '+k)
        snapshot[k]=a[k]
    touch=a.get('snorca_touch')
    guard=isinstance(touch,dict) and touch.get('api')==1 and isinstance(touch.get('generation'),str) and re.fullmatch(r'[0-9a-f]{64}',touch['generation']) is not None
    epoch=s['print_stats'].get('snorca_job_guard_epoch')
    if leased is not None:
        proof=leased()
        require(touch=={'api':1,'generation':None} and type(touch['api']) is int and snapshot==proof['routing'] and
                epoch==proof['epoch'] and re.fullmatch(r'[0-9a-f]{64}',proof['generation']), 'Guarded ACE restore evidence changed')
        guard=True
    # Read-only API/controller provenance; never call an upload or motion command.
    version=request('/api/version',7126)
    require(version['web'].split('+',1)[0]=='2.00','Wrong live MultiACE backend version')
    require(request('/api/health',7126)['status']=='ok','MultiACE backend is not healthy')
    info=request('/printer/info',7125)['result']
    require(info['state']=='ready' and info['software_version']==BUILD,'Wrong running firmware or printer not ready')
    commands=request('/printer/gcode/help',7125)['result']
    schema=request('/openapi.json',7126)
    markers={'SNORCA_CHECK_PA_HEADS','SNORCA_CALIBRATE_LOADED_TOOL','SNORCA_START_JOB','SNORCA_CANCEL_JOB_IF_CURRENT','SNO_TOUCH_BAY'}
    pa='flow_cal_heads' in schema['components']['schemas']['_PreflightPrint']['properties']
    compressed='/api/preflight/gzip-v1' in schema.get('paths',{})
    if guard:
        epoch=s['print_stats'].get('snorca_job_guard_epoch')
        require(markers<=set(commands) and pa and compressed and isinstance(epoch,str) and re.fullmatch(r'[0-9a-f]{32}',epoch) is not None and request('/api/snorca/pa-version',7126).get('revision')==2,'Controller or web compatibility markers are incomplete')
    elif touch is None:
        require(not markers.intersection(commands) and not pa and not compressed,'Stock firmware has unexpected compatibility markers')
    if capture is not None or leased is not None:
        require(version['web']=='2.00+fc2142e0','Unexpected managed provider build')
    if capture is not None:
        require(guard and idle,'Cannot capture idle managed restore evidence')
        capture.update(generation=touch['generation'],epoch=epoch,routing=snapshot)
    return snapshot,guard,idle

class Target:
    def __init__(self,root,manifest,state_reader=read_state,mount_checker=None,reboot=None,fault=None):
        self.root=P(root);self.m=manifest;self.state_reader=state_reader
        self.mount_checker=mount_checker or self.check_mounts
        self.reboot=reboot or self.real_reboot
        self.fault=fault or (lambda _:None)
        self.j=self.path(BACKUP)
        self.files=self.m['files']
        require(self.m.get('firmware')==BUILD and self.m.get('provider')=='2.00' and len(self.files)==11,'Wrong bundled target')
        for rel,entry in self.files.items():
            require(rel.startswith(('/home/lava/klipper/klippy/','/home/lava/moonraker/moonraker/','/oem/apps/multiace/multiace-2.00/')) and '..' not in P(rel).parts, 'Unsafe bundled path')
            require(all(re.fullmatch('[a-f0-9]{64}', entry[k]) for k in ('original','patched')), 'Invalid restore profile digest: '+rel)
        require('/home/lava/klipper/klippy/kinematics/extruder.py' not in self.files,'Stock extruder fallback must remain untouched')

    def path(self,absolute): return self.root/absolute.lstrip('/')
    def boot(self): return self.path('/proc/sys/kernel/random/boot_id').read_text().strip()
    def persistence(self):
        p=self.path('/oem/.debug')
        return p.is_file() and not p.is_symlink()

    def identity(self):
        alias=self.path(PRINTER_DATA_ALIAS)
        canonical=self.path(PRINTER_DATA_ROOT)
        require(alias.is_symlink() and os.readlink(alias)==PRINTER_DATA_ROOT,
                'Unexpected printer_data alias; expected stock /home/lava/printer_data -> /oem/printer_data')
        # Validate directory ancestors on both sides, and the exact canonical
        # root, so foreign aliases and secondary symlinks cannot be followed.
        for p in (*alias.parents,canonical,*canonical.parents):
            require(p.is_dir() and not p.is_symlink(),'Unsafe printer_data directory: '+str(p))
        for n,w in [('BUILD_VERSION',BUILD),('BUILD_PROFILE',PROFILE),('FULLVERSION',BUILD)]:
            require(read(self.path('/etc/'+n)).decode().strip()==w,'Unsupported firmware '+n)
        for rel,expected in self.m['platform_hashes'].items():
            require(sha(read(self.path(rel)))==expected,'Firmware fingerprint mismatch: '+rel)
        package=self.path(PROVIDER)
        latest=package.parent/'latest'
        require(latest.is_symlink() and os.readlink(latest)=='multiace-2.00' and latest.resolve()==package and not package.is_symlink() and package.is_dir(),'Managed MultiACE 2.00 selection missing or changed')
        require(read(package/'VERSION').decode().strip()=='2.00','Wrong managed provider version')
        require(regular(package/'web/backend/vendor/.paxx-dependencies-ready').is_file(),'Managed web dependencies missing')
        # Marker is in extended/multiace per the exact PAXX common.sh.
        marker=self.path(STATE+'/multiace/.multiace-managed')
        require(marker.is_file() and not marker.is_symlink(),'Managed ACE activation marker absent')
        cfg=configparser.RawConfigParser(strict=False)
        cfg.read_string(read(self.path(STATE+'/extended2.cfg')).decode())
        require(cfg.get('components','ace',fallback='')=='multiace','Managed ACE selection is inactive')
        stock=self.path('/overlay/'+self.m['stock_fallback']['path'])
        require(sha(read(stock))==self.m['stock_fallback']['original'],'Stock fallback fingerprint mismatch')
        # Never mutate the stock fallback or a mount target.
        for rel in self.files:
            regular(self.path(rel))
        return package

    def check_mounts(self, expect=None, same_inode=None):
        raw=self.path('/proc/self/mountinfo').read_text().splitlines()
        points={};overlay=False
        for line in raw:
            left,_,right=line.partition(' - ')
            fields=left.split()
            if len(fields)>=6:
                points[fields[4]]=fields[5].split(',')
                superfields=right.split()
                if fields[4]=='/' and superfields and superfields[0]=='overlay':
                    overlay='upperdir=/oem/overlay/upper' in superfields[-1].split(',') and 'workdir=/oem/overlay/work' in superfields[-1].split(',')
        require(overlay,'PAXX root persistence overlay is not verified')
        for target,src in ACTIVE.items():
            live=self.path(target);source=self.path(src)
            require(target in points and 'ro' in points[target],'Managed read-only bind absent: '+target)
            h=sha(read(live))
            e=self.files[src]
            require(h in (e['original'],e['patched']),'Unexpected active mount bytes: '+target)
            if expect: require(h==e[expect],'Active bound bytes have not changed: '+target)
            if same_inode:
                a,b=live.stat(),source.stat()
                require((a.st_dev,a.st_ino)==(b.st_dev,b.st_ino),'Bound provider identity differs: '+target)
        for rel in self.files:
            require(rel not in points,'Refusing to modify a mounted file: '+rel)

    def verify_disk(self,expect=None):
        values={}
        for rel,e in self.files.items():
            h=sha(read(self.path(rel)))
            state='original' if h==e['original'] else 'patched' if h==e['patched'] else 'unknown'
            require(state!='unknown','Unrecognized file bytes: '+rel)
            if expect: require(state==expect,'File not '+expect+': '+rel)
            values[rel]=state
        return values

    def journal(self):
        if not self.j.exists():
            require(not self.j.is_symlink(),'Unexpected journal link')
            return None
        require(self.j.is_dir() and not self.j.is_symlink() and not self.j.stat().st_mode & 0o077 and self.j.stat().st_uid==os.geteuid(),'Unsafe journal directory')
        meta=json.loads(read(self.j/'journal.json'))
        require(meta.get('build')==BUILD and set(meta.get('originals',{}))==set(self.files),'Journal profile mismatch')
        for rel,info in meta['originals'].items():
            require(info.get('file')==sha(rel.encode())+'.original','Unexpected backup name: '+rel)
            metadata=info.get('metadata')
            require(isinstance(metadata,list) and len(metadata)==3 and all(type(x) is int and x>=0 for x in metadata) and metadata[0]<=0o777 and metadata[1]<2**31 and metadata[2]<2**31,'Invalid backup metadata')
            require(sha(read(self.j/info['file']))==self.files[rel]['original'],'Backup checksum mismatch: '+rel)
        return meta

    def save(self,j):
        write_atomic(self.j/'journal.json',json.dumps(j,sort_keys=True).encode())

    @contextlib.contextmanager
    def lock(self):
        p=self.path(LOCK)
        fd=os.open(p,os.O_CREAT|os.O_NOFOLLOW|os.O_WRONLY,0o600)
        try:
            require(stat.S_ISREG(os.fstat(fd).st_mode) and os.fstat(fd).st_uid==os.geteuid() and not os.fstat(fd).st_mode&0o077,'Unsafe transaction lock')
            fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
            yield
        finally: os.close(fd)

    def current(self,postboot=False):
        self.identity();d=self.verify_disk();m=self.journal()
        self.mount_checker(None,None)
        allow_ready=bool(postboot and m and (m['phase'].startswith('verified-') or (m['phase'].startswith('committed-') and self.boot()!=m['boot'])))
        snap,guard,self.strict_idle=self.state_reader(allow_ready=allow_ready)
        return d,m,snap,guard

    def status(self):
        d,m,snap,guard=self.current(postboot=True)
        original=all(v=='original' for v in d.values())
        patched=all(v=='patched' for v in d.values())
        phase=m['phase'] if m else None
        state='unsupported';detail='Incomplete transaction; restore required.';pending=False;needs_verification=False
        if not m and original and not guard:
            self.mount_checker('original',True)
            state='available' if self.persistence() else 'blocked-persistence'
            detail='Exact stock managed package verified; 11-file RC1 bundle available.'
        elif phase=='prepared-install' and original:
            self.mount_checker('original',True)
            state='pending-install';pending=True;detail='Prepared only; live printer unchanged. Reboot confirmation applies fixes.'
        elif phase=='prepared-restore':
            state='pending-restore';pending=True;detail='Verified backups ready; reboot confirmation restores the complete bundle.'
        elif phase in ('committed-install','committed-restore','verified-install','verified-restore'):
            want='patched' if phase.endswith('install') else 'original'
            expected_guard=want=='patched'
            if phase.startswith('committed') and (patched if expected_guard else original) and self.boot()==m['boot']:
                state='pending-install' if expected_guard else 'pending-restore';pending=True;detail='Files committed; reboot still required.'
            elif (patched if expected_guard else original) and guard==expected_guard:
                self.mount_checker(want,True)
                if phase.startswith('committed'):
                    require(snap==m['routing'],'Loaded state or route changed across reboot; inspect printer before use')
                    needs_verification=True
                state='installed' if expected_guard else 'available'
                detail=('Running managed mounts and loaded routes verified; finalize activation receipt.' if needs_verification else 'Running managed mounts, controller guard and activation receipt verified.') if expected_guard else ('Original mounts and loaded routes verified; finalize restore receipt.' if needs_verification else 'Original files and restore receipt verified.')
            elif phase.startswith('committed'):
                state='repair';detail='Activation did not verify; restore the complete verified bundle.'
        elif phase in ('applying-install','applying-restore'):
            state='repair';detail='Interrupted transaction. Restore the verified complete bundle before use.'
        if not self.persistence() and state in ('available','pending-install','pending-restore','repair','installed'):
            state='blocked-persistence';pending=False;detail='Enable PAXX persistent overlay using its supported setting, then reconnect.'
        features={k:{'State':state,'Detail':detail} for k in ('compat','speed','gzip','screen')}
        return dict(Version='2.00',Firmware='PAXX 2.2.0 / 750ff7f managed',Error='',Idle=self.strict_idle,Persistent=self.persistence(),Reboot=pending,NeedsVerification=needs_verification,Features=features,IdleDetail=('Idle. ' if self.strict_idle else 'Post-reboot ready; no apply or restore allowed until Idle. ')+'All sensors read directly; '+str(sum(snap['loaded']))+' of 4 toolheads loaded. No motion.',Steps=['Verified exact managed 2.00 identity and eleven effective file hashes.', 'Stock extruder fallback preserved; managed extruder mount checked separately.',detail,'Touchscreen package is separate; this bundle supplies the controller guard.'])

    def prepare(self,restore):
        require(restore, 'This migration only restores earlier Snorca patches')
        require(self.persistence(),'PAXX persistent overlay is not enabled; nothing changed')
        self.current()
        with self.lock():
            d,m,snap,guard=self.current()
            require(self.persistence(),'PAXX persistence changed')
            require(m is not None, 'No verified 19 RC1 backups')
            require(m['phase'] in ('committed-install','verified-install','applying-restore','prepared-restore'), 'Unrecognized install transaction')
            m['phase']='prepared-restore'
            m['routing']=snap
            self.save(m)
            require(self.state_reader()[0]==snap,'State changed; prepared files only, no live patch applied')
        return self.status()

    def apply_and_reboot(self):
        require(self.persistence(),'PAXX persistent overlay is not enabled')
        self.current()
        with self.lock():
            disk,m,snap,guard=self.current()
            require(m and m['phase'] in ('prepared-install','prepared-restore','committed-install','committed-restore'),'No verified prepared transaction')
            require(snap==m['routing'],'Loaded state changed since Prepare; prepare again')
            phase=m['phase'];install=phase.endswith('install')
            require(not install, 'This migration cannot apply an installation transaction')
            wanted='original'
            start={rel:read(self.path(rel)) for rel in self.files}
            if phase.startswith('prepared'):
                if install:
                    require(all(v=='original' for v in disk.values()) and not guard,'Install source changed')
                    self.mount_checker('original',True)
                # Preserve source inodes before atomic replacement. A read-only bind
                # pins the original inode, so merely restoring bytes to a new inode
                # would leave active identity stale until reboot. A same-filesystem
                # hardlink allows exact inode rollback with the mount left intact.
                links=P(tempfile.mkdtemp(prefix='.source-inodes-',dir=self.j))
                for rel in set(ACTIVE.values()):
                    source=self.path(rel);link=links/sha(rel.encode())
                    os.link(source,link)
                    require(read(link)==start[rel],'Inode backup mismatch')
                fsyncdir(links);fsyncdir(self.j)
                m['phase']='applying-'+('install' if install else 'restore');self.save(m)
                try:
                    for rel,e in self.files.items():
                        self.identity()
                        require(self.persistence(),'Persistence changed mid-transaction')
                        require(self.state_reader()[0]==snap,'Printer state changed during apply')
                        self.mount_checker(None,None)
                        target=self.path(rel)
                        require(read(target)==start[rel],'File changed during apply: '+rel)
                        data=read(self.j/m['originals'][rel]['file'])
                        require(sha(data)==e[wanted],'Target payload checksum mismatch')
                        if start[rel]!=data:
                            write_atomic(target,data,m['originals'][rel]['metadata'])
                        self.fault(rel)
                    self.verify_disk(wanted)
                    require(self.state_reader()[0]==snap,'Loaded state changed before reboot')
                    m['phase']='committed-'+('install' if install else 'restore');m['boot']=self.boot();self.save(m)
                except Exception:
                    # Roll back only known bytes written by this transaction.
                    for rel,r in start.items():
                        now=read(self.path(rel));e=self.files[rel]
                        require(sha(now) in (e['original'],e['patched']),'Unexpected edit prevents automatic rollback')
                        dest=self.path(rel)
                        if rel in ACTIVE.values():
                            saved=links/sha(rel.encode())
                            require(read(saved)==r,'Original inode backup changed')
                            a,b=dest.stat(),saved.stat()
                            if (a.st_dev,a.st_ino)!=(b.st_dev,b.st_ino):
                                tmp=dest.with_name('.snorca19-restore-'+sha(rel.encode())[:16])
                                require(not tmp.exists() and not tmp.is_symlink(),'Restore staging path occupied')
                                os.link(saved,tmp);os.replace(tmp,dest);fsyncdir(dest.parent)
                        elif now!=r: write_atomic(dest,r,m['originals'][rel]['metadata'])
                    require(all(read(self.path(rel))==raw for rel,raw in start.items()),'Automatic rollback incomplete')
                    m['phase']=phase;self.save(m);raise
                finally:
                    # Normal completion/exception: no stale links remain. A hard
                    # interruption may leave evidence; a subsequent explicit restore
                    # is allowed only with verified saved original bytes.
                    if m['phase']!='applying-'+('install' if install else 'restore'):
                        for p in links.iterdir():p.unlink()
                        links.rmdir();fsyncdir(self.j)
            else:
                require(self.boot()==m['boot'],'Already rebooted; do not restart')
                self.verify_disk(wanted)
            os.sync()
            require(self.state_reader()[0]==snap,'Printer state changed before reboot')
            self.reboot()

    def verify_activation(self):
        report=self.status()
        require(report['Features']['compat']['State'] in ('installed','available') and not report['Reboot'],'Activation not verified yet; reconnect when the printer is ready')
        with self.lock():
            m=self.journal()
            require(m is not None and m['phase'] in ('committed-install','committed-restore','verified-install','verified-restore'),'No completed reboot transaction')
            checked=self.status()
            require(checked['Features']['compat']['State'] in ('installed','available') and not checked['Reboot'],'Activation no longer verified')
            if m['phase'].startswith('committed'):
                m['phase']='verified-'+m['phase'].split('-',1)[1]
                m['verified_boot']=self.boot()
                self.save(m)
        return self.status()

    @staticmethod
    def real_reboot():
        print('snorca-reboot-requested',flush=True)
        subprocess.run(['/sbin/reboot'],timeout=15,check=True)
