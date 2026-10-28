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
if __name__=='__main__':unittest.main()
