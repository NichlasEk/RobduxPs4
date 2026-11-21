#!/usr/bin/env python3
"""Host contract tests using real OS descriptors and mocked sceNet functions."""
import argparse
from pathlib import Path
import subprocess
import tempfile
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--sdk',type=Path,default=Path('/opt/openorbis/OpenOrbis/PS4Toolchain'))
p.add_argument('--sanitize',action='store_true')
a=p.parse_args();root=Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(prefix='cordial-network-') as temporary:
 out=Path(temporary);(out/'orbis').symlink_to(a.sdk/'include/orbis',target_is_directory=True)
 cases=[('native_network',['kqueue','socket','close','fcntl','poll']),('native_resolver',['getaddrinfo','freeaddrinfo','gethostbyname_r','malloc','calloc','free','strdup'])]
 for name,wrappers in cases:
  cmd=['cc','-std=c11','-D_GNU_SOURCE','-ffunction-sections','-fdata-sections','-I'+str(out),str(root/(name+'.c')),str(root/(name+'_test.c')),'-Wl,--gc-sections,'+','.join('--wrap='+s for s in wrappers),'-o',str(out/name)]
  if a.sanitize:cmd+=['-fsanitize=address,undefined','-fno-omit-frame-pointer','-g']
  subprocess.run(cmd,check=True);subprocess.run([str(out/name)],check=True)
