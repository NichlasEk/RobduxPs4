#!/usr/bin/env python3
"""Both compiler-known fread/fwrite bounds violations must abort."""
import resource,signal,subprocess,sys,tempfile
from pathlib import Path
args=[str(Path(x).resolve(strict=True)) for x in sys.argv[1:]]
def no_core():resource.setrlimit(resource.RLIMIT_CORE,(0,0))
with tempfile.TemporaryDirectory(prefix='cordial-block-io-fatal-') as work:
 for case in range(2):
  r=subprocess.run(args+[str(case)],cwd=work,capture_output=True,timeout=10,preexec_fn=no_core)
  assert r.returncode==-signal.SIGABRT,(case,r.returncode,r.stdout,r.stderr)
  assert b'BEGIN Android block I/O bounds violation' in r.stdout
print('PASS Android fread/fwrite fortified bounds terminate with SIGABRT')
