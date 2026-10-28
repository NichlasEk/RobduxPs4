import importlib.util, json, os, tempfile, unittest
from pathlib import Path
spec=importlib.util.spec_from_file_location('native_host',Path(__file__).with_name('native_host.py'));host=importlib.util.module_from_spec(spec);spec.loader.exec_module(host)
class HostTests(unittest.TestCase):
 def test_origin(self):
  for url in ['https://roblox.com/','https://www.roblox.com/path?q=private'] :self.assertTrue(host.permitted_url(url))
  for url in ['http://roblox.com','https://notroblox.com','https://roblox.com.evil.test','https://x@roblox.com','https://roblox.com:444','javascript:alert(1)','https://roblox.com/\n'] :self.assertFalse(host.permitted_url(url))
 def test_session(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);s=host.Session(p);s.version=lambda:'1.2.3.4'
   s.handle({'type':'hello'});self.assertTrue((p/'browser-ready').exists())
   host.atomic(p/'out-00000000.msg',b'vocabulary\nclientUrl\nclientTitle')
   host.atomic(p/'out-00000001.msg',b'open\n{"clientUrl":"https://www.roblox.com/test"}')
   event=s.handle({'type':'poll'})['events'][0];self.assertEqual(event['type'],'open')
   for request in [{'type':'bridge','id':'old','url':event['url'],'payload':'{}'}, {'type':'bridge','id':event['id'],'url':'https://evil.test','payload':'{}'}, {'type':'bridge','id':event['id'],'url':event['url'],'payload':'[]'}]:
    with self.assertRaises(ValueError):s.handle(request)
   self.assertFalse((p/'in-00000000.msg').exists())
   s.handle({'type':'bridge','id':event['id'],'url':event['url'],'payload':'{"fixture":true}'})
   self.assertEqual((p/'in-00000000.msg').read_text(),'bridge\n{"fixture":true}')
   self.assertEqual((p/'in-00000000.msg').stat().st_mode&0o777,0o600)
   s.handle({'type':'closed','id':event['id']});self.assertEqual((p/'in-00000001.msg').read_text(),'closed\n{}')
   with self.assertRaises(ValueError):s.handle({'type':'closed','id':event['id']})
   status=(p/'browser-status.json').read_text();self.assertNotIn(event['url'],status);self.assertNotIn('fixture',status)
   self.assertIn('commands',json.loads(status))
 def test_metadata_shapes_and_redaction(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);s=host.Session(p);s.window='owned'
   for params in [ {'feature':'CaptchaShown'}, {'params':{'feature':'CaptchaShown'}}, json.dumps({'params':{'feature':'CaptchaShown'}}) ]:
    payload=json.dumps({'moduleID':'Navigation','functionName':'navigateToFeature','params':params,'callbackID':'secret-callback'})
    reply=s.handle({'type':'bridge','id':'owned','url':'https://www.roblox.com/','payload':payload,'receipt':42})
    self.assertEqual(reply['receipt'],42)
    self.assertEqual(s.commands[-1]['feature'],'CaptchaShown')
   payload=json.dumps({'params':{'feature':'secret-account-value'}})
   s.handle({'type':'bridge','id':'owned','url':'https://www.roblox.com/','payload':payload})
   s.handle({'type':'network','id':'owned','origin':'https://apis.roblox.com','status':401,'route':'secret-path'})
   self.assertEqual(s.network_errors[-1]['route'],'other')
   self.assertNotIn('secret-',(p/'browser-status.json').read_text())
 def test_network_flood_keeps_distinct_failure(self):
  with tempfile.TemporaryDirectory() as tmp:
   s=host.Session(Path(tmp));s.window='owned'
   s.handle({'type':'network','id':'owned','origin':'https://apis.roblox.com','status':401,'route':'rostile'})
   for _ in range(100):s.handle({'type':'network','id':'owned','origin':'https://metrics.roblox.com','status':0,'route':'other'})
   self.assertEqual(len(s.network_errors),2)
   self.assertEqual(s.network_errors[0]['status'],401)
   self.assertEqual(s.network_errors[1]['count'],100)
 def test_native_dispatch_records(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);s=host.Session(p)
   for index,state in enumerate(['started','returned']):
    host.atomic(p/f'out-{index:08d}.msg',('dispatch\n'+json.dumps({'sequence':0,'state':state,'elapsed_ms':25*index})).encode())
   self.assertEqual(s.handle({'type':'poll'})['events'],[])
   self.assertEqual([e['state'] for e in s.dispatches],['started','returned'])
   self.assertEqual(s.dispatches[-1]['elapsed_ms'],25)
 def test_network_header_presence(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);s=host.Session(p);s.window='owned'
   base={'type':'network','id':'owned','origin':'https://apis.roblox.com','status':401,'route':'rotating_client_prelude'}
   s.handle({**base,'credentials':{'authorization':False,'cookie':True,'csrf':False,'extra':'secret-token'}})
   self.assertEqual(s.network_errors[-1]['credentials'],{'authorization':False,'cookie':True,'csrf':False})
   s.handle({**base,'credentials':{'authorization':'secret-token','cookie':True,'csrf':False}})
   self.assertIsNone(s.network_errors[-1]['credentials'])
   self.assertNotIn('secret-token',(p/'browser-status.json').read_text())
 def test_response_metadata(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);s=host.Session(p);s.window='owned'
   good={'type':'response_error','id':'owned','origin':'https://apis.roblox.com','route':'captcha','status':403,'result':'json_errors','codes':[73],'messages':[]}
   s.handle(good);self.assertEqual(s.response_errors[-1]['codes'],[73])
   for bad in [{**good,'codes':['secret']},{**good,'messages':['secret']},{**good,'origin':'https://evil.test'},{**good,'id':'stale'},{**good,'shape':{'root':'secret'}},{**good,'shape':{'secret':'string'}}]:
    with self.assertRaises(ValueError):s.handle(bad)
   self.assertNotIn('secret',(p/'browser-status.json').read_text())
 def test_native_availability(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);s=host.Session(p)
   host.atomic(p/'out-00000000.msg',b'availability\nfalse')
   host.atomic(p/'out-00000001.msg',b'availability\ntrue')
   self.assertEqual(s.handle({'type':'poll'})['events'],[])
   self.assertEqual(json.loads((p/'browser-status.json').read_text())['availability'],[False,True])
 def test_failure_log(self):
  with tempfile.TemporaryDirectory() as tmp:
   root=Path(tmp);mailbox=root/'cordial-web';mailbox.mkdir(mode=0o700)
   logs=root/'cordial-activity/appData/logs';logs.mkdir(parents=True)
   log=logs/'fixture_last.log';log.write_bytes(b'Load generic challenge failed\n')
   s=host.Session(mailbox)
   self.assertEqual(s.handle({'type':'poll'})['events'],[]) # ignore pre-window failure
   s.counts['opened']=1
   with log.open('ab') as f:f.write(b'private-token Load generic chall')
   self.assertEqual(s.handle({'type':'poll'})['events'],[])
   with log.open('ab') as f:f.write(b'enge failed private-password\n')
   self.assertEqual(s.handle({'type':'poll'})['events'],[{'type':'failure','reason':'generic_challenge_failed'}])
   self.assertEqual(s.handle({'type':'poll'})['events'],[]) # no replay
   status=(mailbox/'browser-status.json').read_text()
   self.assertNotIn('private-',status)
   self.assertEqual(json.loads(status)['failure'],'generic_challenge_failed')
if __name__=='__main__':unittest.main()
