import json
import os
import tempfile
import unittest
from pathlib import Path
from session_store import identity_blob, prepare

class SessionStoreTest(unittest.TestCase):
    def test_identity(self):
        data=dict(userId=42,membershipType=0,isUnder13=False,hasRobloxSubscription=False,username='Dummy',displayName='Dummy',countryCode='SE')
        self.assertTrue(identity_blob(json.dumps(data).encode()).startswith(b'RSI1'))
        self.assertEqual(identity_blob(b''),b'')
        for change in ({'userId':True},{'username':''},{'isUnder13':0},{'username':'secret\0value'}):
            with self.assertRaises(ValueError) as caught: identity_blob(json.dumps({**data,**change}).encode())
            self.assertNotIn('secret',str(caught.exception))
    def test_private_lock_and_logout(self):
        with tempfile.TemporaryDirectory() as d:
            root,fd=prepare(Path(d)/'session')
            self.assertEqual(root.stat().st_mode&0o777,0o700)
            self.assertEqual((root/'identity-bootstrap').stat().st_mode&0o777,0o600)
            with self.assertRaises(BlockingIOError):prepare(root)
            os.close(fd)
            (root/'identity.json').write_bytes(b'')
            root,fd=prepare(root);self.assertEqual((root/'identity-bootstrap').read_bytes(),b'');os.close(fd)
    def test_symlink_refused(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);(p/'target').mkdir();(p/'session').symlink_to(p/'target')
            with self.assertRaises(ValueError):prepare(p/'session')

if __name__=='__main__':unittest.main()
