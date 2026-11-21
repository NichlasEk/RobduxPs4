#!/usr/bin/env python3
"""One-shot RBDX00002 replacement using a verified, current ShellCore session.
No savedata deletion. Requires a staged candidate and installed rollback hash.
Sessions are valid only within the current uninterrupted console boot.
"""
import argparse, hashlib, importlib.util, json, os, sys, time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]
DOOM=ROOT.parents[1]/'Doom3-Ps4'
sys.path.insert(0,str(DOOM/'tools/ps4remote/probe'))
sys.path.insert(0,str(DOOM/'tools/ps4remote'))
from debug_client import DebugClient
from sprx_exports import export
spec=importlib.util.spec_from_file_location('receiver',DOOM/'tools/ps4remote/receiver-client.py')
receiver=importlib.util.module_from_spec(spec);spec.loader.exec_module(receiver)
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--preflight',type=Path,required=True);p.add_argument('--session',type=Path,required=True)
p.add_argument('--port',type=int,default=12801)
p.add_argument('--operation',choices=['replace','restore'],default='replace',help='Separate one-shot journal for explicit restoration of an earlier package')
a=p.parse_args();pre=json.loads(a.preflight.read_text());s=json.loads(a.session.read_text())
package=pre['package'];rollback=pre['rollback'];transfer=pre['transfer']
assert package['title_id']==rollback['title_id']=='RBDX00002'
for item in (package,rollback):
 with open(item['path'],'rb') as f:assert hashlib.file_digest(f,'sha256').hexdigest()==item['sha256']
assert pre['installed_sha256']==rollback['sha256']
assert transfer['readback_matches'] and transfer['sha256']==package['sha256']
# One journal per operation/candidate; unknown outcomes require inspection, never retry.
journal=ROOT/'build/remote-control'/(a.operation+'-'+package['sha256']+'.json')
r=dict(title='RBDX00002',operation=a.operation,state='preflight',started=time.time(),package=package)
with journal.open('x') as f:json.dump(r,f)
def save():
 with journal.open('w') as f:json.dump(r,f,indent=2);f.flush();os.fsync(f.fileno())
key=(DOOM/'artifacts/remote-receiver/receiver.key').read_text().strip()
def call(endpoint,body=None):return receiver.call('192.168.32.229',a.port,key,endpoint,body)
c=DebugClient('192.168.32.229',timeout=15)
try:
 assert c.version()['firmware_raw']==960
 pid=s['pid'];c.identity(pid,'NPXS20000')
 assert c.call(pid,s['stub'],s['getpid'],[])==pid
 assert not any(p['name']=='eboot.bin' and c.info(p['pid'])['title_id']=='RBDX00002' for p in c.processes())
 health=call('health');assert health['bgft_init']==0 and health['bgft_register_available'] and health['bgft_task']==-1
 base=next(m['start'] for m in c.maps(pid) if m['name']=='libSceAppInstUtil.sprx' and m['prot']==5)
 funcs={}
 for name in ['sceAppInstUtilInitialize','sceAppInstUtilAppUnInstall']:
  off,code=export(DOOM/'artifacts/remote-receiver/console-modules/libSceAppInstUtil.sprx',name)
  assert c.read(pid,base+off,len(code))==code;funcs[name]=base+off
 assert c.call(pid,s['stub'],funcs['sceAppInstUtilInitialize'],[])==0
 ptr=s['scratch'];data=b'RBDX00002\0';c.write(pid,'NPXS20000',ptr,data,c.read(pid,ptr,len(data)))
 r['state']='uninstall_submitting';save()
 r['uninstall']=c.call(pid,s['stub'],funcs['sceAppInstUtilAppUnInstall'],[ptr]);save();assert r['uninstall']==0
 r['state']='register_submitting';save()
 r['register']=call('bgft-register','RBDX00002 '+package['sha256']);save();assert r['register']['code']==0
 task=str(r['register']['task']);r['state']='start_submitting';save()
 r['start']=call('bgft-start',task);save();assert r['start']['code']==0
 r['state']='install_started';save()
except Exception as e:r.update(error=str(e),state='unconfirmed');save();raise
finally:c.close();print(json.dumps(r,indent=2))
