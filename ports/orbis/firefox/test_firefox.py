"""Real headless Firefox: document-start bridge -> native host -> private mailbox.
Local fixture only. Never signs in or contacts Roblox.
"""
import http.server, threading, tempfile, subprocess, os, signal, time, json
from pathlib import Path
from native_host import atomic
ROOT=Path(__file__).resolve().parents[3]
class Handler(http.server.BaseHTTPRequestHandler):
 def log_message(self,*args):pass
 def do_POST(self):
  assert self.path == '/captcha/fixture'
  body=b'{"errors":[{"code":73,"message":"private-fixture-secret"}]}'
  self.send_response(403);self.send_header('Content-Type','application/json');self.send_header('Cache-Control','no-store');self.end_headers();self.wfile.write(body)
 def do_GET(self):
  body=b'''<!doctype html><meta charset="utf-8"><title>Bridge fixture</title><script>
  let answers=0;
  window.Roblox={Hybrid:{Bridge:{nativeCallback(id,ok,value){
    if(id !== 'fixture-callback' || ok !== true || Object.keys(value).length !== 0) throw Error('bad reply');
    answers++;
    window.__globalRobloxAndroidBridge__.executeRoblox(JSON.stringify({moduleID:'Fixture',functionName:'answered',params:{answers}}));
    fetch('/captcha/fixture',{method:'POST'}).then(async response=>{
      const body=await response.text();
      if(response.status!==403 || body!=='{"errors":[{"code":73,"message":"private-fixture-secret"}]}')throw Error('response changed');
      window.__globalRobloxAndroidBridge__.executeRoblox(JSON.stringify({moduleID:'Fixture',functionName:'errorBodyPreserved'}));
    });
  }}}};
  window.addEventListener('load',()=>{
    if(navigator.userAgent.includes('Firefox/')&&navigator.userAgent.includes('ROBLOX Android App')&&navigator.userAgent.includes('Hybrid()')) {
      window.__globalRobloxAndroidBridge__.executeRoblox(JSON.stringify({moduleID:'Navigation',functionName:'navigateToFeature',params:{params:{feature:'CaptchaShown'}},callbackID:'fixture-callback'}));
    }
  });</script>Fixture only.'''
  self.send_response(200);self.send_header('Content-Type','text/html');self.end_headers();self.wfile.write(body)
def wait(predicate,seconds=40):
 deadline=time.monotonic()+seconds
 while time.monotonic()<deadline:
  if predicate():return
  time.sleep(.1)
 raise RuntimeError('Firefox fixture timed out; inspect build/webbridge-firefox-fixture.log')
def main():
 server=http.server.HTTPServer(('127.0.0.1',18764),Handler);threading.Thread(target=server.serve_forever,daemon=True).start()
 try:
  with tempfile.TemporaryDirectory(prefix='firefox-fixture-',dir=ROOT/'build') as tmp:
   p=Path(tmp);out=(ROOT/'build/webbridge-firefox-fixture.log').open('w')
   process=subprocess.Popen(['python3',str(Path(__file__).with_name('start.py')),'--directory',str(p),'--fixture'],stdout=out,stderr=out,start_new_session=True)
   try:
    wait(lambda:(p/'browser-ready').exists())
    atomic(p/'out-00000000.msg',b'vocabulary\nurl\ntitle')
    atomic(p/'out-00000001.msg',b'open\n{"url":"http://127.0.0.1:18764/fixture.html"}')
    wait(lambda:(p/'in-00000000.msg').exists())
    kind,body=(p/'in-00000000.msg').read_text().split('\n',1)
    assert kind=='bridge' and json.loads(body)=={'moduleID':'Navigation','functionName':'navigateToFeature','params':{'params':{'feature':'CaptchaShown'}},'callbackID':'fixture-callback'}
    wait(lambda:(p/'in-00000001.msg').exists())
    kind,body=(p/'in-00000001.msg').read_text().split('\n',1)
    assert kind=='bridge' and json.loads(body)=={'moduleID':'Fixture','functionName':'answered','params':{'answers':1}}
    wait(lambda:(p/'in-00000002.msg').exists())
    kind,body=(p/'in-00000002.msg').read_text().split('\n',1)
    assert kind=='bridge' and json.loads(body)=={'moduleID':'Fixture','functionName':'errorBodyPreserved'}
    wait(lambda:bool(json.loads((p/'browser-status.json').read_text())['response_errors']))
    status=(p/'browser-status.json').read_text();error=json.loads(status)['response_errors'][0]
    assert error['status']==403 and error['codes']==[73] and error['messages']==[]
    assert 'private-fixture-secret' not in status
    atomic(p/'out-00000002.msg',b'close\n{}')
    wait(lambda:json.loads((p/'browser-status.json').read_text())['event']=='engine closed window')
    assert not (p/'in-00000003.msg').exists(), 'engine close must not echo user close'
    print('PASS real Firefox UA, page -> mailbox -> receipt -> page nativeCallback -> mailbox; noncached POST 403 code captured with original body preserved; engine close')
   finally:
    os.killpg(process.pid,signal.SIGTERM)
    try:process.wait(timeout=8)
    except subprocess.TimeoutExpired:os.killpg(process.pid,signal.SIGKILL);process.wait()
    out.close()
 finally:server.shutdown();server.server_close()
if __name__=='__main__':main()
