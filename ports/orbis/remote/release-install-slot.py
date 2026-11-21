#!/usr/bin/env python3
"""Release only our worker's completed local BGFT slot after package readback.
Does not cancel/delete a platform task. Receiver0.24 otherwise keeps its one-shot
local guard forever. Verifies own worker code, task progress and installed hash.
"""
import argparse,json,sys,struct,importlib.util,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3];DOOM=ROOT.parents[1]/'Doom3-Ps4'
sys.path.insert(0,str(DOOM/'tools/ps4remote/probe'));sys.path.insert(0,str(DOOM/'tools/ps4remote'))
from debug_client import DebugClient
spec=importlib.util.spec_from_file_location('receiver',DOOM/'tools/ps4remote/receiver-client.py');receiver=importlib.util.module_from_spec(spec);spec.loader.exec_module(receiver)
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--task',type=int,required=True);p.add_argument('--verification',type=Path,required=True);p.add_argument('--preflight',type=Path,required=True);a=p.parse_args()
v=json.loads(a.verification.read_text());pre=json.loads(a.preflight.read_text());assert v['package_matches'] and v['sha256']==pre['package']['sha256'] and pre['package']['title_id']=='RBDX00002'
key=(DOOM/'artifacts/remote-receiver/receiver.key').read_text().strip()
def call(endpoint,body=None):return receiver.call('192.168.32.229',12802,key,endpoint,body)
h=call('health');assert h['role']=='worker' and h['bgft_task']==a.task
status=call('bgft-status',str(a.task));assert status['code']==status['error']==0 and status['transferred']==status['total']==pre['package']['bytes']
c=DebugClient('192.168.32.229');journal=ROOT/'build/remote-control'/('release-install-'+str(time.time_ns())+'.json');r=dict(task=a.task,health_pid=h['pid'],status=status,state='preflight')
def save():journal.write_text(json.dumps(r,indent=2))
save()
try:
 pid=h['pid'];assert c.version()['firmware_raw']==960
 info=c.identity(pid,'RMTT00001');assert info['path']=='/app0/remote-worker.self'
 base=next(m['start'] for m in c.maps(pid) if m['name']=='executable' and m['prot']==5)
 elf=(DOOM/'build/remote-receiver/worker.elf').read_bytes()
 for offset,length in [(0x50,512),(0x5cc90,16)]:assert c.read(pid,base+offset,length)==elf[0x4000+offset:0x4000+offset+length]
 address=base+0x98094;r.update(address=address,state='reset-submitting');save()
 c.write(pid,'RMTT00001',address,struct.pack('<i',-1),struct.pack('<i',a.task))
 after=call('health');assert after['pid']==pid and after['bgft_task']==-1
 r['state']='completed_local_slot_released';save();print(r['state'])
finally:c.close()
