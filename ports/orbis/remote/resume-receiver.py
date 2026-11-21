#!/usr/bin/env python3
"""One-shot activation of our existing Receiver from debugger-host ShellCore.
9.60 only. Verifies native code; never edits ShellCore code or credentials.
Installing RPC adds its dedicated thread and private allocation to ShellCore.
"""
import argparse,json,struct,time,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3]
DOOM=ROOT.parents[1]/'Doom3-Ps4'
sys.path.insert(0,str(DOOM/'tools/ps4remote/probe'))
p=argparse.ArgumentParser();p.add_argument('--session',type=Path,required=True);p.add_argument('--worker-session',type=Path,required=True);a=p.parse_args()
s=json.loads(a.session.read_text());w=json.loads(a.worker_session.read_text());pid=s['pid'];worker=w['pid']
from debug_client import DebugClient,utc
c=DebugClient('192.168.32.229');out=(ROOT/'build/remote-control')/('resume-'+str(time.time_ns())+'.json');r=dict(started=utc(),target='RMTT00001')
def save():out.write_text(json.dumps(r,indent=2)+'\n')
save()
try:
 assert c.version()['firmware_raw']==960
 c.identity(pid,'NPXS20000');c.identity(worker,'RMTT00001')
 maps=c.maps(pid);wm=c.maps(worker)
 kernel=next(m for m in maps if m['name']=='libkernel_sys.sprx' and m['prot']==5)
 code=c.read(pid,kernel['start'],kernel['end']-kernel['start'])
 pattern=bytes.fromhex('48c7c0140000004989ca0f057201c3')
 assert code.count(pattern)==1
 getpid=kernel['start']+code.index(pattern)
 user=struct.unpack('<Q',c.read(worker,0x494098,8))[0]
 source=next(m for m in wm if m['start']<=user<m['end'])
 dest=next(m for m in maps if m['name']==source['name'] and m['prot']==5)
 foreground=dest['start']+user-source['start']
 assert c.read(pid,foreground,64)==c.read(worker,user,64)
 system=next(m for m in maps if m['name']=='libSceSystemService.sprx' and m['prot']==5)['start']
 init=system+0x5820;launch=system+0x5dc0
 assert c.read(pid,init,16)==bytes.fromhex('488d3d29a80300e95408000090909090')
 assert c.read(pid,launch,32)==bytes.fromhex('4989c84889d14889f24889fe488d3d7da20300e9184e00009090909090909090')
 stub=s['stub'];scratch=s['scratch']
 assert c.read(pid,stub+76,1)==b'\0','RPC already in flight'
 assert c.call(pid,stub,getpid,[])==pid
 def write(off,data):c.write(pid,'NPXS20000',scratch+off,data,c.read(pid,scratch+off,len(data)))
 write(0,struct.pack('<i',-1));assert c.call(pid,stub,foreground,[scratch])==0
 user=struct.unpack('<i',c.read(pid,scratch,4))[0];assert user>=0
 r['user']=user;r['init']=c.call(pid,stub,init,[]);save();assert r['init']==0
 write(64,b'RMTT00001\0');write(96,struct.pack('<Ii4I',24,user,0,0,0,0));write(128,struct.pack('<i',-1))
 r['state']='submitting';save();r['submission']=c.call(pid,stub,launch,[scratch+64,0,scratch+96,scratch+128]);r['ticket']=struct.unpack('<i',c.read(pid,scratch+128,4))[0];r['state']='returned_effect_unverified';save()
 assert r['submission']==0,'Receiver start rejected; inspect pending launch tickets'
 # Collect this known ticket only after it has had a chance to complete.
 import urllib.request
 opener=urllib.request.build_opener(urllib.request.ProxyHandler({}))
 deadline=time.monotonic()+10
 while True:
  try:
   with opener.open('http://192.168.32.229:12802/v1/health',timeout=1) as response:health=json.load(response)
   if health['pid']==worker:break
  except OSError:pass
  if time.monotonic()>deadline:raise TimeoutError('Worker resume unconfirmed')
  time.sleep(.25)
 result_fn=system+0x5de0
 assert c.read(pid,result_fn,16)==bytes.fromhex('89fe488d3d67a20300e9625100009090')
 r['state']='result-collecting';save()
 r['async_result']=c.call(pid,stub,result_fn,[r['ticket']]);r['state']='worker_health_verified_result_collected'
except Exception as e:r.update(state='unconfirmed',error=str(e));raise
finally:r['finished']=utc();save();c.close();print(json.dumps(dict(journal=str(out),**r),indent=2))
