#!/usr/bin/env python3
"""Close only the foreground RBDX00002 through verified console exports."""
import argparse,json,sys,struct,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]
DOOM=ROOT.parents[1]/'Doom3-Ps4'
sys.path.insert(0,str(DOOM/'tools/ps4remote/probe'))
from debug_client import DebugClient
from sprx_exports import export
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--session',type=Path,required=True)
a=parser.parse_args()
session=json.loads(a.session.read_text())
out=ROOT/'build/remote-control'
out.mkdir(exist_ok=True)
record={'started':time.time(),'title':'RBDX00002','state':'preflight'}
journal=out/('close-'+str(time.time_ns())+'.json')
def save():journal.write_text(json.dumps(record,indent=2))
save()
c=DebugClient('192.168.32.229',timeout=10)
try:
    assert c.version()['firmware_raw']==960
    shell=next(p for p in c.processes() if p['name']=='SceShellCore')
    pid=shell['pid'];c.identity(pid,'NPXS20000');maps=c.maps(pid)
    def resolve(module,name):
        base=next(m['start'] for m in maps if m['name']==module and m['prot']==5)
        offset,code=export(DOOM/'artifacts/remote-receiver/console-modules'/module,name)
        assert c.read(pid,base+offset,len(code))==code,'Export fingerprint mismatch'
        return base+offset
    names=['sceSystemServiceGetAppIdOfBigApp','sceLncUtilGetAppTitleId','sceSystemServiceKillApp']
    functions={n:resolve('libSceSystemService.sprx',n) for n in names}
    getpid=resolve('libkernel_sys.sprx','getpid')
    assert session['pid']==pid,'Session belongs to another ShellCore'
    stub=session['stub'];scratch=session['scratch']
    assert c.read(pid,stub+76,1)==b'\0','RPC already in flight'
    record.update(pid=pid,stub=stub,scratch=scratch,functions=functions,getpid=getpid);save()
    assert c.call(pid,stub,getpid,[])==pid
    appid=c.call(pid,stub,functions[names[0]],[])&0xffffffff
    if appid==0xffffffff:
        record['state']='no_foreground_big_app';save();print(record['state']);raise SystemExit(0)
    c.write(pid,'NPXS20000',scratch,bytes(64),c.read(pid,scratch,64))
    assert c.call(pid,stub,functions[names[1]],[appid,scratch])==0
    title=c.read(pid,scratch,64).split(b'\0')[0].decode()
    assert title=='RBDX00002',title
    targets=[p['pid'] for p in c.processes() if p['name']=='eboot.bin' and c.info(p['pid'])['title_id']=='RBDX00002']
    assert len(targets)==1
    record.update(appid=appid,target_pid=targets[0],state='close-submitting');save()
    rc=c.call(pid,stub,functions[names[2]],[appid,0xffffffff,0,0])
    record.update(result=rc,state='returned');save()
    assert rc==0,hex(rc)
    deadline=time.monotonic()+15
    while any(p['pid']==targets[0] for p in c.processes()):
        if time.monotonic()>deadline:raise TimeoutError('Exit unconfirmed; do not retry')
        time.sleep(.5)
    record['state']='process_exit_observed';save()
    print('close verified; journal',journal)
finally:
    c.close();save()
