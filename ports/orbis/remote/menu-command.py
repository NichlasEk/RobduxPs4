#!/usr/bin/env python3
"""Send one bounded menu button through GoldHEN FTP; inspect log for effect."""
import argparse,ftplib,io,uuid
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('button',choices=['a','b','back','fallback','configured'])
p.add_argument('--host',default='192.168.32.229');a=p.parse_args()
buttons={'a':0x8000,'b':0x1000,'back':0x2000,'fallback':0x4000,'configured':8}
with ftplib.FTP() as f:
 f.connect(a.host,2121,timeout=15);f.login()
 path='/data/robdux-weekend/menu-command'
 if any(n.rsplit('/',1)[-1]=='menu-command' for n in f.nlst('/data/robdux-weekend')):
  raise SystemExit('An unconsumed command exists; inspect before sending another')
 temporary=path+'.'+uuid.uuid4().hex+'.tmp'
 f.storbinary('STOR '+temporary,io.BytesIO(('%x\n'%buttons[a.button]).encode()))
 f.rename(temporary,path)
print('Command queued; application log is the effect check')
