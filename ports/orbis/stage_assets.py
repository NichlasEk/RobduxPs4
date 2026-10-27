"""Extract an immutable, local APK asset tree for engine filesystem reads."""
import hashlib
from pathlib import Path
import shutil
import stat
import zipfile


def stage_assets(apk: Path, target: Path):
    # Require a fresh directory so existing symlinks/files cannot redirect writes.
    if target.exists() or target.is_symlink():
        raise ValueError('asset target must not exist')
    with zipfile.ZipFile(apk) as archive:
        entries = []
        seen = set()
        total = 0
        for info in archive.infolist():
            if not info.filename.startswith('assets/'):
                continue
            name = info.filename[len('assets/'):]
            if info.is_dir():
                continue
            if not name or '\\' in name or any(p in ('', '.', '..') for p in name.split('/')):
                raise ValueError('unsafe APK asset path')
            kind = stat.S_IFMT(info.external_attr >> 16)
            if kind not in (0, stat.S_IFREG) or name in seen:
                raise ValueError('nonregular or duplicate APK asset')
            seen.add(name)
            total += info.file_size
            if info.file_size > 128 * 1024 * 1024 or total > 1024 * 1024 * 1024 or len(seen) > 20000:
                raise ValueError('APK assets exceed staging limits')
            entries.append((info, name))
        if not any(name.startswith('content/') for _, name in entries):
            raise ValueError('APK contains no engine content')
        target.mkdir(mode=0o700)
        manifest = []
        try:
            for info, name in entries:
                output = target / name
                output.parent.mkdir(parents=True, exist_ok=True)
                digest = hashlib.sha256()
                size = 0
                with archive.open(info) as source, output.open('xb') as sink:
                    while block := source.read(1024 * 1024):
                        size += len(block)
                        if size > info.file_size:
                            raise ValueError('APK asset size mismatch')
                        digest.update(block)
                        sink.write(block)
                if size != info.file_size:
                    raise ValueError('truncated APK asset')
                manifest.append(dict(path=name, bytes=size, sha256=digest.hexdigest()))
        except BaseException:
            shutil.rmtree(target)
            raise
    return manifest
