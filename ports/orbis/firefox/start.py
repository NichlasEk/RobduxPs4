#!/usr/bin/env python3
"""Start only a disposable Firefox profile; never alter a daily-use profile."""
import argparse, json, os, subprocess, signal
from pathlib import Path

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--directory',type=Path,required=True)
    parser.add_argument('--fixture',action='store_true');parser.add_argument('--fixture-headed',action='store_true');args=parser.parse_args()
    if args.fixture_headed and not args.fixture:parser.error('--fixture-headed requires --fixture')
    os.umask(0o077)
    here=Path(__file__).resolve().parent;root=here.parents[2]
    directory=args.directory.resolve();directory.mkdir(mode=0o700,parents=True,exist_ok=True);directory.chmod(0o700)
    host=Path.home()/'.mozilla/native-messaging-hosts/org.eutherworks.robdux_web.json';host.parent.mkdir(parents=True,exist_ok=True)
    manifest={'name':'org.eutherworks.robdux_web','description':'Local Robdux shad WebView transport','path':str(here/'native_host.py'),'type':'stdio','allowed_extensions':['robdux-verifier@eutherworks.local']}
    if host.exists() and json.loads(host.read_text())!=manifest:raise SystemExit('Native host name already used by another installation')
    host.write_text(json.dumps(manifest));host.chmod(0o600)
    extension=here/'extension'
    if args.fixture:
        import shutil
        extension=directory/'fixture-extension';shutil.copytree(here/'extension',extension,dirs_exist_ok=True)
        m=json.loads((extension/'manifest.json').read_text());m['permissions'].append('http://127.0.0.1/*');(extension/'manifest.json').write_text(json.dumps(m))
    executable=root/'build/firefox-tools/node_modules/.bin/web-ext'
    if not executable.exists():raise SystemExit('Install pinned web-ext first; see README')
    env=os.environ.copy();env['CORDIAL_WEB_DIR']=str(directory);env['CORDIAL_WEB_FIXTURE']='1' if args.fixture else '0'
    command=[str(executable),'run','--source-dir',str(extension),'--firefox','/usr/bin/firefox','--no-reload','--start-url','about:blank']
    if args.fixture and not args.fixture_headed:command+=['--arg=-headless']
    process=subprocess.Popen(command,env=env)
    def stop(*_):
        process.terminate()
    signal.signal(signal.SIGTERM,stop);signal.signal(signal.SIGINT,stop)
    raise SystemExit(process.wait())
if __name__=='__main__':main()
