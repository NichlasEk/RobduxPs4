#!/usr/bin/env python3
"""Build a private, self-contained hardware boot candidate. Never include sessions."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import xml.etree.ElementTree as ET
from stage_assets import stage_assets
from client_release import client_release

ROOT = Path(__file__).resolve().parents[2]
TITLE = 'RBDX00001'
CONTENT = 'IV0000-RBDX00001_00-ROBDUXBOOT000001'
ALLOWED = {'libkernel.so', 'libSceAudioOut.so', 'libScePad.so', 'libSceUserService.so',
           'libSceImeDialog.so', 'libSceSysmodule.so', 'libSceRandom.so', 'libSceNet.so',
           'libSceHttp.so', 'libSceSsl.so',
           'libSceSaveData.so', 'libSceGnmDriver.so', 'libSceVideoOut.so', 'libSceSystemService.so'}


def sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build-dir', type=Path, default=ROOT/'build/orbis-loader-opt')
    p.add_argument('--inputs', type=Path, default=ROOT/'build/roblox-input')
    p.add_argument('--output', type=Path, required=True, help='New directory; never overwrite a candidate')
    p.add_argument('--sdk', type=Path, default=Path('/opt/openorbis/OpenOrbis/PS4Toolchain'))
    p.add_argument('--pkgtool', type=Path, default=Path('/opt/pacbrew/ps4/openorbis/bin/linux/PkgTool.Core'))
    p.add_argument('--weekend', action='store_true', help='Build the separate RBDX00002 weekend test title')
    p.add_argument('--disk-shader-cache', action='store_true', help='Persist compiled SPIR-V shaders on disk')
    p.add_argument('--session-shader-cache', action='store_true', help='Retain 32 MiB RAM shader cache alongside disk cache')
    p.add_argument('--no-heap-guard', action='store_true', help='Disable the 32 MiB quarantine heap guard diagnostic')
    p.add_argument('--texture-cache-128', action='store_true', help='Enable 128 MiB persistent texture cache and hash lookup hints')
    p.add_argument('--disconnect-context', action='store_true', help='Enable lightweight disconnect reason recovery')
    p.add_argument('--save-cache', action='store_true', help='Use the dedicated SaveData cache volume with storage measurements')
    p.add_argument('--menu-profile', action='store_true', help='Bounded native menu timing, without payloads or URLs')
    p.add_argument('--raw-syscall-probe', action='store_true', help='Log the native Orbis result of Android raw syscall numbers 257 and 138')
    p.add_argument('--runtime-only', action='store_true', help='Build a zero-Roblox public open-source runtime PKG (client loaded from /data/robdux/clients/)')
    p.add_argument('--version', help='SFO version as NN.NN; defaults to the stable package version')
    a = p.parse_args()
    title = 'RBDX00002' if a.weekend else TITLE
    content = 'IV0000-RBDX00002_00-ROBDUXWEEKEND002' if a.weekend else CONTENT
    version = a.version or ('00.25' if a.weekend else '00.01')
    if not re.fullmatch(r'[0-9]{2}\.[0-9]{2}', version):
        p.error('--version must use NN.NN')
    os.umask(0o077)
    output = a.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    stage = output/'stage'
    stage.mkdir()
    elf = a.build_dir.resolve()/'linker/client_probe.elf'
    dynamic = subprocess.check_output(['readelf', '-d', elf], text=True)
    needed = re.findall(r'\(NEEDED\).*?\[(.*?)\]', dynamic)
    if not needed or set(needed)-ALLOWED:
        raise ValueError('Unexpected executable dependencies: '+str(needed))
    (output/'imports.txt').write_text(subprocess.check_output(['readelf', '-Ws', elf], text=True))
    shutil.copy2(elf, output/'client_probe.elf')  # exact symbols retained with package
    env = dict(os.environ, OO_PS4_TOOLCHAIN=str(a.sdk))
    def run(*args):
        subprocess.run([str(x) for x in args], check=True, cwd=stage, env=env)
    run(a.sdk/'bin/linux/create-fself', '-in='+str(elf),
        '-out='+str(output/'client_probe.oelf'), '--eboot', stage/'eboot.bin', '--paid', '0x3800000000000011')
    for directory in ('sce_sys/about', 'sce_module', 'licenses'):
        (stage/directory).mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT/'ports/orbis/package/icon0.png', stage/'sce_sys/icon0.png')
    shutil.copy2(a.sdk/'samples/piglet/sce_sys/about/right.sprx', stage/'sce_sys/about/right.sprx')
    for name in ('libc.prx', 'libSceFios2.prx'):
        shutil.copy2(a.sdk/'samples/SDL2/sce_module'/name, stage/'sce_module'/name)
    release = None
    if not a.runtime_only:
        shutil.copy2(a.inputs/'libroblox.so', stage/'libroblox.so')
        shutil.copy2(a.inputs/'candidate-0.apk', stage/'assets.apk')
        release = client_release(stage/'assets.apk', stage/'libroblox.so')
        (output/'client-release.json').write_text(json.dumps(release, indent=2))
        stage_assets(stage/'assets.apk', stage/'assets')
        if not (stage/'assets/ssl/cacert.pem').stat().st_size:
            raise ValueError('Missing APK CA roots')
        settings = (a.inputs/'client-settings.json').read_bytes()
        if len(settings)>8*1024*1024 or not isinstance(json.loads(settings).get('applicationSettings'), dict):
            raise ValueError('Invalid client settings')
        (stage/'client-settings.json').write_bytes(settings)
    shutil.copy2(ROOT/'docs/traces/native-flag-names.txt', stage/'native-flag-names.txt')
    # Hardware RAM identity, never the workstation RAM advertised by the runner.
    markers = {'client-jni-onload':'1', 'client-activity':'1', 'client-pad':'1',
               'client-direct-memory':'1', 'client-session':'1',
               'client-startup-progress':'1', 'client-session-shader-cache':'1',
               'client-observation-seconds':'0', 'client-gl-integer-compatibility':'1',
               'client-gl-guarded-dispatch':'1',
               'client-gl-version-diagnostic':'1',
               'client-android-api-diagnostic':'33'}
    if release is not None:
        markers['client-cordial-identity-diagnostic'] = f"{release['engine_version']} 8192 android"
    label = version[1:] if version.startswith('0') else version
    if a.weekend:
        from package.weekend.assets import build
        build(output,stage,a.sdk,label if a.runtime_only else None)
        if a.runtime_only:
            markers['client-runtime-version'] = version
        markers['client-direct-pad']='1'
        markers['client-observation-seconds']='0'
    if a.weekend and not a.no_heap_guard: markers['client-native-heap-guard']='1'
    if a.disk_shader_cache:
        if not a.session_shader_cache:
            markers.pop('client-session-shader-cache', None)
        markers['client-disk-shader-cache'] = '1'
    if a.texture_cache_128: markers['client-texture-cache-128']='1'
    if a.disconnect_context: markers['client-disconnect-context']='1'
    if a.save_cache: markers['client-save-cache']='1'
    if a.menu_profile: markers['client-menu-profile']='1'
    if a.raw_syscall_probe: markers['client-raw-syscall-probe']='1'
    for name, value in markers.items():
        (stage/name).write_text(value+'\n')
    shutil.copy2(ROOT/'LICENSE', stage/'licenses/Cordial-LICENSE')
    shutil.copy2(a.sdk/'LICENSE', stage/'licenses/OpenOrbis-LICENSE')
    if (stage/'assets').exists() and any(path.is_symlink() for path in (stage/'assets').rglob('*')):
        raise ValueError('Packaged assets must contain only regular files and directories')
    if a.runtime_only:
        forbidden = [p.relative_to(stage).as_posix() for p in stage.rglob('*')
                     if 'roblox' in p.name.lower() or p.suffix.lower() == '.apk' or p.relative_to(stage).parts[0] == 'assets']
        if forbidden:
            raise ValueError('Runtime-only package must contain zero Roblox files: ' + str(forbidden))
    sfo = stage/'sce_sys/param.sfo'
    run(a.pkgtool, 'sfo_new', sfo)
    for key, value in {'APP_TYPE':1, 'ATTRIBUTE':0, 'DOWNLOAD_DATA_SIZE':0, 'SYSTEM_VER':0}.items():
        run(a.pkgtool, 'sfo_setentry', sfo, key, '--type', 'Integer', '--maxsize', 4, '--value', value)
    app_title = 'Robdux PS4' if a.runtime_only else ('Robdux - Helgtest' if a.weekend else 'Robdux PS4 - Boot Test')
    for key, size, value in [('APP_VER',8,version), ('VERSION',8,version), ('CATEGORY',4,'gd'),
                              ('CONTENT_ID',48,content), ('TITLE_ID',12,title),
                              ('TITLE',128,app_title)]:
        run(a.pkgtool, 'sfo_setentry', sfo, key, '--type', 'Utf8', '--maxsize', size, '--value', value)
    files = {x.relative_to(stage).as_posix():sha(x) for x in sorted(stage.rglob('*')) if x.is_file()}
    # Do not pass asset names through a shell or create-gp4's space-separated parser.
    run(a.sdk/'bin/linux/create-gp4', '-out='+str(output/'package.gp4'), '--content-id='+content,
        '--files', 'eboot.bin sce_sys/param.sfo sce_sys/icon0.png')
    tree = ET.parse(output/'package.gp4')
    entries = tree.getroot().find('files'); entries.clear()
    directories = tree.getroot().find('rootdir'); directories.clear()
    for name in files:
        ET.SubElement(entries, 'file', targ_path=name, orig_path=str(stage/name))
        node = directories
        for part in Path(name).parts[:-1]:
            child = next((d for d in node if d.attrib.get('targ_name')==part), None)
            if child is None:
                child = ET.SubElement(node, 'dir', targ_name=part)
            node = child
    ET.indent(tree)
    tree.write(output/'package.gp4', encoding='utf-8', xml_declaration=True)
    run(a.pkgtool, 'pkg_build', output/'package.gp4', output)
    if a.runtime_only:
        package = output / f'Robdux-PS4-Runtime-{label}.pkg'
    else:
        package = output/(f'Robdux-Guarded-{label}.pkg' if a.weekend else f'Robdux-PS4-Boot-Test-{label}.pkg')
    (output/(content+'.pkg')).rename(package)
    digest = sha(package)
    (output/(package.name+'.sha256')).write_text(digest+'  '+package.name+'\n')
    manifest = dict(title_id=title, content_id=content, version=version, package=str(package),
                    sha256=digest, bytes=package.stat().st_size, stage=str(stage), files=files,
                    elf_sha256=sha(elf), needed=needed, markers=markers,
                    source_revision=subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip(),
                    source_changes=subprocess.check_output(['git','status','--short'],cwd=ROOT,text=True),
                    local_proprietary_inputs=not a.runtime_only, bundled_session=False, physical_boot_verified=False)
    (output/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    print(json.dumps({k:manifest[k] for k in ('package','sha256','bytes','title_id')}, indent=2))


if __name__ == '__main__':
    main()
