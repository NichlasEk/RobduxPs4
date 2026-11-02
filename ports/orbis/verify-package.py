#!/usr/bin/env python3
"""Extract a local candidate and compare every payload file and SFO field."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import importlib.util

spec = importlib.util.spec_from_file_location('package_client', Path(__file__).with_name('package-client.py'))
pack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack)


def sfo(path):
    data = path.read_bytes()
    magic, version, keys, values, count = struct.unpack_from('<4sIIII', data)
    if magic != b'\x00PSF':
        raise ValueError('Invalid SFO')
    fields = {}
    for i in range(count):
        key, fmt, length, capacity, value = struct.unpack_from('<HHIII', data, 20+i*16)
        name = data[keys+key:].split(b'\0',1)[0].decode()
        fields[name] = (fmt, data[values+value:values+value+length])
    return fields


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('manifest', type=Path)
    p.add_argument('--pkgtool', default='/opt/pacbrew/ps4/openorbis/bin/linux/PkgTool.Core')
    a = p.parse_args()
    m = json.loads(a.manifest.read_text())
    package = Path(m['package'])
    if pack.sha(package) != m['sha256']:
        raise ValueError('PKG checksum mismatch')
    import tempfile
    out = Path(tempfile.mkdtemp(prefix='extracted-', dir=a.manifest.resolve().parent))
    subprocess.run([a.pkgtool,'pkg_extract',str(package),str(out)],check=True)
    root = out/'uroot'
    rows = subprocess.check_output([a.pkgtool,'pkg_listentries',str(package)],text=True).splitlines()
    for key, name in [('ICON0_PNG','icon0.png'), ('PARAM_SFO','param.sfo')]:
        row = next(x.split() for x in rows if x.split()[-1:] == [key])
        subprocess.run([a.pkgtool,'pkg_extractentry',str(package),row[3],str(root/'sce_sys'/name)],check=True)
    original = sfo(Path(m['stage'])/'sce_sys/param.sfo')
    packed = sfo(root/'sce_sys/param.sfo')
    if any(packed.get(k)!=v for k,v in original.items()):
        raise ValueError('SFO application field changed')
    for name, digest in m['files'].items():
        if name != 'sce_sys/param.sfo' and pack.sha(root/name) != digest:
            raise ValueError('Payload mismatch: '+name)
    actual = {x.relative_to(root).as_posix() for x in root.rglob('*') if x.is_file()}
    # PkgTool generates the package keystone rather than taking it from staging.
    if actual != set(m['files']) | {'sce_sys/keystone'}:
        raise ValueError('Unexpected or missing payload files: '+str(actual.symmetric_difference(m['files'])))
    result = dict(passed=True, files_verified=len(m['files']), sha256=m['sha256'], extracted_root=str(root),
                  generated_keystone_sha256=pack.sha(root/'sce_sys/keystone'),
                  title_id=packed['TITLE_ID'][1].rstrip(b'\0').decode(), physical_boot_verified=False)
    (a.manifest.parent/'extraction-check.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result,indent=2))


if __name__ == '__main__':
    main()
