import hashlib
from pathlib import Path
import stat
import tempfile
import unittest
import warnings
import zipfile
from stage_assets import stage_assets


class AssetStaging(unittest.TestCase):
    def test_roundtrip_and_rejections(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            apk, target = root/'test.apk', root/'out'
            def archive(extra=None):
                with warnings.catch_warnings():
                    warnings.simplefilter('ignore', UserWarning)
                    with zipfile.ZipFile(apk, 'w', zipfile.ZIP_DEFLATED) as z:
                        z.writestr('assets/content/test.bin', b'engine-content')
                        z.writestr('classes.dex', b'not-an-asset')
                        if extra is not None:
                            z.writestr(extra, b'bad')
            archive()
            manifest = stage_assets(apk, target)
            self.assertEqual(manifest, [dict(path='content/test.bin', bytes=14, sha256=hashlib.sha256(b'engine-content').hexdigest())])
            self.assertEqual((target/'content/test.bin').read_bytes(), b'engine-content')
            self.assertFalse((target/'classes.dex').exists())
            with self.assertRaises(ValueError):
                stage_assets(apk, target)
            target = root/'bad'
            symlink = zipfile.ZipInfo('assets/content/link')
            symlink.external_attr = (stat.S_IFLNK | 0o777) << 16
            for entry in ['assets/../escape', 'assets//absolute', 'assets/content/./bad', 'assets/content/../../escape', 'assets/content\\bad', 'assets/content/test.bin', symlink]:
                archive(entry)
                with self.assertRaises(ValueError):
                    stage_assets(apk, target)
                self.assertFalse(target.exists())
            # A regular file used as another file's parent fails and cleans up.
            archive('assets/content/test.bin/child')
            with self.assertRaises(FileExistsError):
                stage_assets(apk, target)
            self.assertFalse(target.exists())
            with zipfile.ZipFile(apk, 'w') as z:
                z.writestr('assets/no-content', b'x')
            with self.assertRaises(ValueError):
                stage_assets(apk, target)


if __name__ == '__main__':
    unittest.main()
