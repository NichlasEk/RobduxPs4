"""Local session plumbing. Never print cookie or identity contents."""
import fcntl
import json
import os
import struct
from pathlib import Path


def identity_blob(raw):
    if not raw:
        return b""
    if len(raw) > 16384:
        raise ValueError("session identity exceeds limit")
    try:
        data = json.loads(raw)
        uid, membership = data['userId'], data['membershipType']
        under, subscription = data['isUnder13'], data.get('hasRobloxSubscription', False)
        if type(uid) is not int or not 0 < uid < 2**63 or type(membership) is not int or not 0 <= membership < 2**31:
            raise ValueError()
        if type(under) is not bool or type(subscription) is not bool:
            raise ValueError()
        result = b'RSI1' + struct.pack('<qiBB', uid, membership, under, subscription)
        for key in ('username', 'displayName', 'countryCode'):
            value = data.get(key, '')
            if type(value) is not str or '\0' in value or (key == 'username' and not value):
                raise ValueError()
            value = value.encode('utf-8')
            if len(value) > 4096:
                raise ValueError()
            result += struct.pack('<I', len(value)) + value
        return result
    except (ValueError, KeyError, TypeError, UnicodeError, struct.error):
        raise ValueError('invalid session identity (contents withheld)') from None


def prepare(directory):
    directory = Path(directory).expanduser().absolute()
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    if directory.is_symlink() or directory.stat().st_uid != os.getuid():
        raise ValueError('session directory must be owned by this user and not a symlink')
    directory.chmod(0o700)
    lock = os.open(directory / '.lock', os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        identity = directory / 'identity.json'
        raw = b''
        if identity.exists():
            if identity.is_symlink() or identity.stat().st_size > 16384:
                raise ValueError('invalid session identity file')
            raw = identity.read_bytes()
        body = identity_blob(raw)
        temporary = directory / 'identity-bootstrap.tmp'
        fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_TRUNC | os.O_NOFOLLOW, 0o600)
        with os.fdopen(fd, 'wb') as stream:
            stream.write(body)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, directory / 'identity-bootstrap')
        for p in directory.iterdir():
            if p.is_symlink() or not p.is_file():
                raise ValueError('unexpected entry in session directory')
            p.chmod(0o600)
        return directory, lock  # Caller holds lock until the emulator exits.
    except BaseException:
        os.close(lock)
        raise
