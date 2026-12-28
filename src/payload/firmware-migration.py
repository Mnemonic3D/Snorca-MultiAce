# Executed with the restricted managed19_restore module in the same namespace.
import csv
import importlib.util
import socket
import urllib.error

def file_sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()

def checked_package(target, patched):
    """The provider's own Disable command recursively cleans this directory."""
    package = target.path(PROVIDER)
    require({p.name for p in package.parent.iterdir()} == {'latest', package.name},
            'Extra files in the managed package directory. Preserve and move them before upgrading.')
    for line in target.path('/proc/self/mountinfo').read_text().splitlines():
        point=line.split()[4]
        require(point != str(P(PROVIDER).parent) and not point.startswith(str(P(PROVIDER).parent)+'/'),
                'Unexpected nested mount in the managed package')
    allowed = dict(target.m['package_files'])
    if patched:
        for rel,entry in target.files.items():
            if rel.startswith(PROVIDER+'/'):
                allowed[rel[len(PROVIDER)+1:]]=entry['patched']
    vendor = package/'web/backend/vendor'
    known_distributions = set('fastapi uvicorn httpx pydantic websockets python_multipart pyserial starlette typing_extensions annotated_types pydantic_core typing_inspection annotated_doc anyio idna certifi httpcore h11 click httptools python_dotenv pyyaml uvloop watchfiles sniffio exceptiongroup'.split())
    for record in vendor.glob('*.dist-info/RECORD'):
        require(not record.parent.is_symlink() and not record.is_symlink(), 'Unsafe Python package metadata')
        name = record.parent.name.rsplit('-',1)[0].lower()
        require(name in known_distributions, 'Unrecognized installed Python distribution: '+name)
        for rel,digest,size in csv.reader(record.read_text().splitlines()):
            parts=P(rel).parts
            # pip --target relocates console scripts from the wheel's bin directory.
            if '..' in parts and len(parts)>=3 and all(s=='..' for s in parts[:-2]) and parts[-2]=='bin':
                rel='/'.join(parts[-2:])
            require(rel and not P(rel).is_absolute() and '..' not in P(rel).parts, 'Unrecognized installed Python package path')
            path=vendor/rel
            if not path.exists() and rel.endswith('.pyc'):
                continue
            key=path.relative_to(package).as_posix()
            if not digest:
                require(path==record or rel.endswith('.pyc'), 'Unexpected unhashed Python dependency file')
                if path==record: allowed[key]=file_sha(record)
                continue
            require(digest.startswith('sha256='),'Unrecognized dependency file checksum')
            expected=base64.urlsafe_b64decode(digest.split('=',1)[1]+'==').hex()
            require(len(expected)==64 and allowed.get(key,expected)==expected,'Conflicting Python file receipt')
            allowed[key]=expected
    allowed['web/backend/vendor/.paxx-dependencies-ready']=sha(b'multiACE web dependencies installed\n')
    dirs={str(parent) for name in allowed for parent in P(name).parents}
    seen=set()
    for root,dnames,fnames in os.walk(package):
        for name in dnames+fnames:
            path=P(root)/name
            require(not path.is_symlink(), 'Unexpected link in managed provider: '+str(path))
            rel=path.relative_to(package).as_posix()
            if name in dnames:
                require(rel in dirs or (name=='__pycache__' and str(P(rel).parent) in dirs), 'Unknown directory in provider: '+rel)
                continue
            require(path.is_file(), 'Unexpected special or linked provider file: '+rel)
            if rel in allowed:
                require(file_sha(path)==allowed[rel],'Modified managed provider file: '+rel)
                seen.add(rel)
            else:
                try: source=importlib.util.source_from_cache(str(path))
                except (ValueError,NotImplementedError): source=''
                require(bool(source) and P(source).relative_to(package).as_posix() in allowed,
                        'Unrecognized managed provider file: '+rel)
    require(set(allowed)==seen, 'Managed provider is missing a recorded file')
    inc=target.path(STATE+'/klipper/multiace.cfg')
    require(inc.is_symlink() and os.readlink(inc) in ('../ace.cfg', STATE+'/ace.cfg', '/home/lava/printer_data/config/extended/ace.cfg')
            and inc.resolve()==target.path(STATE+'/ace.cfg'), 'Unrecognized managed configuration include')
    require(read(target.path(STATE+'/multiace/.multiace-managed'))==b'', 'Altered provider activation marker')

def assert_source(target,s):
    require(os.geteuid()==0,'A verified root SSH connection is required')
    for filename,expected in [('BUILD_VERSION',BUILD),('FULLVERSION',BUILD),('BUILD_PROFILE',PROFILE)]:
        require(read(target.path('/etc/'+filename)).decode().strip()==expected,'Printer has a different firmware build or profile')
    product=request('/machine/system_info',7125)['result']['system_info']['product_info']
    require(product['serial_number']==s['Serial'] and product['machine_type']=='Snapmaker U1','Different printer identity')
    require(s['Build']==BUILD and s['Profile']==PROFILE and s['BootID']==target.boot(),'Printer changed since the last check')
    status=request('/firmware-config/api/status')['version']['items']
    values={i['label']:i['value'] for i in status}
    require(values['Active Firmware']==s['Slot'] and s['Slot'] in ('A','B') and values['Version']==BUILD and values['Profile']==PROFILE,'Firmware slot or profile changed')
    queue=request('/server/job_queue/status',7125)['result']
    require(queue.get('queued_jobs')==[], 'The printer has queued jobs')
    heaters=['heater_bed','extruder','extruder1','extruder2','extruder3']
    objects=request('/printer/objects/query?print_stats&virtual_sdcard&idle_timeout&'+'&'.join(heaters),7125)['result']['status']
    require(objects['print_stats']['state'] in ('standby','complete','cancelled') and objects['virtual_sdcard']['is_active'] is False and objects['idle_timeout']['state']=='Idle' and all(objects[h]['target']==0 for h in heaters),'Wait until the printer is idle with heaters off')
    require(request('/printer/info',7125)['result']['state']=='ready','Klipper is not ready')

def disabled_source(t):
    cfg=configparser.RawConfigParser(strict=False)
    cfg.read_string(read(t.path(STATE+'/extended2.cfg')).decode())
    require(cfg.get('components','ace',fallback='')=='none','PAXX still selects MultiACE')
    for rel in (STATE+'/multiace/.multiace-managed',STATE+'/klipper/multiace.cfg',str(P(PROVIDER).parent)):
        require(not os.path.lexists(t.path(rel)), 'PAXX provider removal has not completed')
    mounts={x.split()[4] for x in t.path('/proc/self/mountinfo').read_text().splitlines()}
    require(not mounts.intersection(t.m['mount_targets']), 'Managed module still mounted')
    try:
        listener=socket.create_connection(('127.0.0.1',7126), timeout=2)
    except ConnectionRefusedError:
        pass
    else:
        listener.close()
        raise RuntimeError('Managed MultiACE web service still running')
    for rel,e in t.files.items():
        if not rel.startswith(PROVIDER+'/'):
            require(sha(read(t.path(rel)))==e['original'], 'An old Snorca firmware patch is still active: '+rel)
    for rel,h in t.m['platform_hashes'].items():
        require(sha(read(t.path(rel)))==h,'Changed firmware platform file: '+rel)
    require(sha(read(t.path('/'+t.m['stock_fallback']['path']))) == t.m['stock_fallback']['original'], 'Stock extruder fallback not restored')
    j=t.journal()
    require(j is None or j['phase']=='verified-restore','The earlier Snorca restore was not completed')
    commands=request('/printer/gcode/help',7125)['result']
    require(not {'SNORCA_CHECK_PA_HEADS','SNORCA_CALIBRATE_LOADED_TOOL','SNO_TOUCH_BAY'}.intersection(commands),'Klipper still exposes old Snorca operations')

def inspect_source(t,s):
    assert_source(t,s)
    if not s['Managed']:
        disabled_source(t)
        return 'disabled'
    require(s['MultiACE'].split('+')[0]=='2.00', 'Requires managed MultiACE 2.00')
    state=t.status()
    require(state['Idle'] and state['Persistent'],'PAXX persistent overlay and idle printer required')
    phase=(t.journal() or {}).get('phase')
    compat=state['Features']['compat']['State']
    if compat=='installed' and phase in ('verified-install','committed-install'):
        checked_package(t,True)
        return 'restore'
    if compat=='repair' and phase=='applying-restore':
        require(t.state_reader()[0]==t.journal()['routing'], 'Routing changed during the interrupted restore')
        return 'restore'
    if compat=='pending-restore' and phase in ('prepared-restore','committed-restore'):
        return 'restore-reboot'
    require(compat=='available' and phase in (None,'committed-restore','verified-restore'), 'Resolve the prior patch transaction before upgrading')
    checked_package(t,False)
    return 'disable'

def migrate(req):
    t=Target('/',req['Bundle'])
    s=req['Snapshot']
    state=inspect_source(t,s)
    if req['Action']=='inspect':
        return state
    if req['Action']=='restore' and state in ('restore','restore-reboot'):
        if state=='restore':
            t.prepare(True)
        assert_source(t,s)
        t.apply_and_reboot()
        return 'reboot'
    if req['Action']=='disable' and state=='disable':
        if (t.journal() or {}).get('phase')=='committed-restore':
            t.verify_activation()
        with t.lock():
            require(inspect_source(t,s)=='disable','Printer changed before disabling')
            # Firmware Config owns file removal, service shutdown and its reboot.
            class NoRedirect(urllib.request.HTTPRedirectHandler):
                def redirect_request(self,*a,**kw): raise RuntimeError('Firmware Config redirected the request')
            opener=urllib.request.build_opener(NoRedirect(),urllib.request.ProxyHandler({}))
            action=urllib.request.Request('http://127.0.0.1/firmware-config/api/settings/ace/none',data=b'',method='POST')
            with opener.open(action,timeout=120) as result:
                require(result.status==200,'PAXX did not accept disable')
                # Further proof requires a new boot ID and a fresh verification.
                response=result.read(65537)
                require(len(response)<=65536 and b'SUCCESS: Setting updated successfully' in response.splitlines(),
                        'PAXX did not confirm disabling managed MultiACE. Reconnect and inspect the printer.')
            return 'reboot'
    raise RuntimeError('Unexpected migration step. Reconnect and check the printer.')

if __name__=='__main__':
    try:
        print(json.dumps({'State':migrate(json.load(sys.stdin))}))
    except Exception as e:
        print(json.dumps({'Error':str(e)}))
        sys.exit(1)
