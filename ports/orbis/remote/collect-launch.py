#!/usr/bin/env python3
"""Collect a completed Robdux launch ticket once, after its worker resumes."""
import argparse,json,sys,os
from pathlib import Path
ROOT=Path(__file__).resolve().parents[3];DOOM=ROOT.parents[1]/'Doom3-Ps4'
sys.path.insert(0,str(DOOM/'tools/ps4remote/probe'))
from debug_client import DebugClient
from worker_scope import WorkerScope
import urllib.request
p=argparse.ArgumentParser(description=__doc__);p.add_argument('journal',type=Path);a=p.parse_args()
r=json.loads(a.journal.read_text());assert r['title']=='RBDX00002' and r['submission']==0 and r['state'] in ('robdux_process_observed','launch_not_observed')
assert r['credential_restored'] and 'result_collection' not in r
# Prove the worker is awake before queueing an RPC; suspended RPCs can time out
# at the host and still execute after resume.
opener=urllib.request.build_opener(urllib.request.ProxyHandler({}))
with opener.open('http://192.168.32.229:12802/v1/health',timeout=3) as response:health=json.load(response)
assert health['pid']==r['pid'] and health['role']=='worker'
c=DebugClient('192.168.32.229');pid=r['pid']
def save():
 with a.journal.open('w') as f:json.dump(r,f,indent=2);f.flush();os.fsync(f.fileno())
try:
 scope=WorkerScope(c,pid);assert hex(scope.proc)==r['proc'] and hex(scope.cred)==r['cred']
 base=next(m['start'] for m in c.maps(pid) if m['name']=='libSceSystemService.sprx' and m['prot']==5)
 fn=base+0x5de0
 assert c.read(pid,fn,16)==bytes.fromhex('89fe488d3d67a20300e9625100009090')
 assert c.read(pid,r['stub']+76,1)==b'\0'
 r['result_collection']='submitting';save()
 result=c.call(pid,r['stub'],fn,[r['ticket']]);r.update(result_collection='returned',async_result=result);save()
 print('Launch result:',hex(result))
finally:c.close()
