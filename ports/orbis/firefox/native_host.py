#!/usr/bin/env python3
"""Firefox native messaging to the explicitly enabled Orbis diagnostic mailbox.
No URLs, payloads, cookies or credentials are written to diagnostic logs.
"""
import json, os, re, struct, sys, secrets, stat, fcntl, time
from pathlib import Path
from urllib.parse import urlsplit
LIMIT = 256 * 1024

def permitted_url(value):
    if not isinstance(value, str) or len(value) > 32768 or any(ord(c) < 32 for c in value):
        return False
    try:
        u = urlsplit(value)
        return (u.scheme == 'https' and not u.username and not u.password and
                u.port in (None, 443) and (u.hostname == 'roblox.com' or
                (u.hostname or '').endswith('.roblox.com')))
    except ValueError:
        return False

def atomic(path, value):
    tmp = path.with_suffix('.tmp')
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    try:
        with os.fdopen(fd, 'wb') as out:
            out.write(value)
        tmp.replace(path)
    finally:
        tmp.unlink(missing_ok=True)

class Session:
    def __init__(self, directory):
        self.directory = Path(directory).resolve(strict=True)
        mode = self.directory.stat()
        if mode.st_uid != os.getuid() or stat.S_IMODE(mode.st_mode) != 0o700:
            raise ValueError('mailbox ownership/mode')
        self.read_seq = self.write_seq = 0
        self.keys = None
        self.window = None
        self.fixture = os.environ.get('CORDIAL_WEB_FIXTURE') == '1'
        self.started = time.monotonic()
        self.dispatches = []
        self.log_offsets = {}
        self.failure = None
        self.commands = []
        self.network_errors = []
        self.response_errors = []
        self.availability = []
        self.counts = {'opened': 0, 'bridge_delivered': 0, 'closed': 0, 'rejected': 0}

    def status(self, event):
        atomic(self.directory / 'browser-status.json', json.dumps({'event': event, **self.counts, 'commands': self.commands, 'network_errors': self.network_errors, 'failure': self.failure, 'dispatches': self.dispatches, 'response_errors': self.response_errors, 'availability': self.availability}).encode())

    def send(self, kind, payload):
        data = (kind + '\n' + payload).encode('utf-8')
        if len(data) > LIMIT or '\x00' in payload:
            raise ValueError('payload size')
        atomic(self.directory / f'in-{self.write_seq:08d}.msg', data)
        self.write_seq += 1

    def version(self):
        for path in (self.directory.parent / 'cordial-activity/appData/logs').glob('*last.log'):
            found = re.match(r'(\d+\.\d+\.\d+\.\d+)_', path.name)
            if found:
                return found[1]
        raise ValueError('client version unavailable')

    def observe_failure(self):
        # Only a fixed engine marker is exported. Never expose raw log lines.
        # Incremental, bounded reads; carry only the marker-sized boundary tail.
        marker = b'Load generic challenge failed'
        failed = False
        for path in (self.directory.parent / 'cordial-activity/appData/logs').glob('*last.log'):
            if path.is_symlink():
                continue
            try:
                info = path.stat()
                offset, tail, inode = self.log_offsets.get(path, (0, b'', info.st_ino))
                if inode != info.st_ino or info.st_size < offset:
                    offset, tail = 0, b''
                with path.open('rb') as stream:
                    stream.seek(offset)
                    data = stream.read(65536)
                    offset = stream.tell()
            except OSError:
                continue  # Log rotation must not interrupt bridge delivery.
            if self.counts['opened'] and marker in tail + data:
                failed = True
            self.log_offsets[path] = (offset, (tail + data)[-len(marker)+1:], info.st_ino)
        if failed and self.failure is None:
            self.failure = 'generic_challenge_failed'
            self.status('engine reported verifier failure')
            return {'type': 'failure', 'reason': self.failure}
        return None

    def handle(self, request):
        kind = request.get('type')
        if kind == 'hello':
            atomic(self.directory / 'browser-ready', b'1\n')
            self.status('ready')
            return {'type': 'hello', 'fixture': self.fixture}
        if kind == 'poll':
            events = []
            failure = self.observe_failure()
            for _ in range(8):
                p = self.directory / f'out-{self.read_seq:08d}.msg'
                if not p.exists():
                    break
                if p.is_symlink() or p.stat().st_size > LIMIT:
                    raise ValueError('invalid mailbox record')
                raw = p.read_text(); p.unlink(); self.read_seq += 1
                op, payload = raw.split('\n', 1)
                if op == 'vocabulary':
                    self.keys = payload.split('\n')
                    if len(self.keys) != 2: raise ValueError('vocabulary')
                elif op == 'open':
                    if not self.keys: raise ValueError('no vocabulary')
                    obj = json.loads(payload); url = obj.get(self.keys[0])
                    fixture_url = self.fixture and url == 'http://127.0.0.1:18764/fixture.html'
                    if not (permitted_url(url) or fixture_url): raise ValueError('unsupported URL')
                    version = '0.0.0.0' if fixture_url else self.version()
                    if self.window: events.append({'type': 'close', 'id': self.window})
                    self.failure = None
                    failure = None  # A prior attempt must not fail the new window.
                    self.window = secrets.token_hex(16)
                    ua = f'ROBLOX Android App {version} Tablet Hybrid() Cordial RobloxApp/{version} (GlobalDist; Cordial)'
                    events.append({'type': 'open', 'id': self.window, 'url': url, 'ua': ua})
                    self.counts['opened'] += 1; self.status('window requested')
                elif op == 'availability':
                    if payload not in ('true','false'): raise ValueError('availability metadata')
                    self.availability = (self.availability + [payload == 'true'])[-16:]
                    self.status('availability answered')
                elif op == 'dispatch':
                    obj = json.loads(payload)
                    seq, state, elapsed = obj.get('sequence'), obj.get('state'), obj.get('elapsed_ms')
                    if type(seq) is not int or seq < 0 or state not in ('started', 'returned') or type(elapsed) is not int or elapsed < 0:
                        raise ValueError('dispatch metadata')
                    self.dispatches = (self.dispatches + [{'sequence': seq, 'state': state, 'elapsed_ms': elapsed, 'session_ms': round((time.monotonic()-self.started)*1000)}])[-32:]
                    self.status('native dispatch ' + state)
                elif op == 'close':
                    if self.window: events.append({'type': 'close', 'id': self.window})
                    self.window = None; self.status('engine closed window')
                else:
                    raise ValueError('unsupported engine event')
            if failure: events.append(failure)
            return {'type': 'events', 'events': events}
        if kind in ('bridge', 'closed'):
            if not self.window or request.get('id') != self.window:
                raise ValueError('stale window')
            if kind == 'closed':
                self.send('closed', '{}'); self.window = None
                self.counts['closed'] += 1; self.status('user closed window')
            else:
                url = request.get('url')
                if not permitted_url(url) and not (self.fixture and url == 'http://127.0.0.1:18764/fixture.html'):
                    raise ValueError('bridge origin')
                payload = request.get('payload')
                if not isinstance(payload, str) or not isinstance(json.loads(payload), dict):
                    raise ValueError('bridge JSON object required')
                value = json.loads(payload)
                def name(v):
                    return v if isinstance(v, str) and re.fullmatch(r'[A-Za-z][A-Za-z0-9_.]{0,63}', v) else '?'
                entry = {'module': name(value.get('moduleID')), 'function': name(value.get('functionName')), 'sequence': self.write_seq, 'session_ms': round((time.monotonic()-self.started)*1000)}
                params = value.get('params')
                # Structure only: identify wrapped/stringified envelopes without
                # exporting their contents, callback IDs or challenge tokens.
                def shape(v):
                    return 'object' if isinstance(v, dict) else 'string' if isinstance(v, str) else 'other'
                entry['params_type'] = shape(params)
                if isinstance(params, str):
                    try: params = json.loads(params)
                    except ValueError: params = None
                if isinstance(params, dict):
                    entry['nested_params_type'] = shape(params.get('params'))
                    navigation = params.get('params', params)
                    if isinstance(navigation, str):
                        try: navigation = json.loads(navigation)
                        except ValueError: navigation = None
                    if isinstance(navigation, dict):
                        feature = navigation.get('feature')
                        entry['feature_present'] = isinstance(feature, str)
                        # Feature is a protocol identifier, like module/function.
                        # Keep its bounded name, never navigation data or callback IDs.
                        entry['feature'] = name(feature)
                self.commands = (self.commands + [entry])[-16:]
                self.send('bridge', payload)
                self.counts['bridge_delivered'] += 1; self.status('bridge delivered')
            return {'type': 'ack', 'operation': kind, 'receipt': request.get('receipt')}
        if kind == 'response_error':
            if not self.window or request.get('id') != self.window: raise ValueError('stale response')
            origin = request.get('origin')
            if origin != 'https://apis.roblox.com' and not (self.fixture and origin == 'http://127.0.0.1:18764'):
                raise ValueError('response origin')
            code, route, result = request.get('status'), request.get('route'), request.get('result')
            if type(code) is not int or code not in (401,403) or route not in ('captcha','challenge','rotating_client_prelude'):
                raise ValueError('response metadata')
            if result not in ('timeout','too_large','json_errors','json_other','not_json','stream_error'): raise ValueError('response result')
            codes, messages = request.get('codes'), request.get('messages')
            if not isinstance(codes,list) or len(codes)>16 or any(type(c) is not int or abs(c)>9007199254740991 for c in codes): raise ValueError('response codes')
            if not isinstance(messages,list) or len(messages)>16 or any(m not in ('csrf_validation_failed','authentication_token_missing','challenge_required') for m in messages): raise ValueError('response messages')
            shape = request.get('shape', {})
            fields = ('root','errors','error','code','errorCode','errorMessage','message','success','challengeId','challengeType','challengeMetadata')
            types = ('null','array','object','string','number','boolean')
            if not isinstance(shape,dict) or any(k not in fields or v not in types for k,v in shape.items()): raise ValueError('response shape')
            self.response_errors = (self.response_errors + [{'host':urlsplit(origin).hostname,'status':code,'route':route,'result':result,'codes':codes,'messages':messages,'shape':shape}])[-16:]
            self.status('response error observed')
            return {'type':'ack','operation':kind,'status':code,'codes':codes}
        if kind == 'network':
            if request.get('id') != self.window: raise ValueError('stale diagnostic')
            code = request.get('status')
            if not isinstance(code, int) or code < 0 or code > 599: raise ValueError('status')
            # Origin only, no path/query, no request/response bodies.
            origin = request.get('origin')
            if not isinstance(origin, str) or not permitted_url(origin) or urlsplit(origin).path not in ('', '/'):
                raise ValueError('network origin')
            # Route labels are closed enums; never store paths, IDs or queries.
            route = request.get('route')
            if route not in ('rotating_client_prelude', 'challenge', 'rostile', 'captcha', 'login', 'metrics', 'other'):
                route = 'other'
            entry = {'host': urlsplit(origin).hostname, 'status': code, 'route': route}
            credentials = request.get('credentials')
            if isinstance(credentials, dict) and all(type(credentials.get(k)) is bool for k in ('authorization','cookie','csrf')):
                entry['credentials'] = {k:credentials[k] for k in ('authorization','cookie','csrf')}
            else:
                entry['credentials'] = None
            match = next((item for item in self.network_errors if all(item.get(k) == v for k, v in entry.items())), None)
            if match:
                match['count'] += 1
            else:
                entry['count'] = 1
                self.network_errors = (self.network_errors + [entry])[-32:]
            self.status('network failure observed')
            return {'type': 'ack', 'operation': 'network'}
        if kind == 'error':
            self.status('Firefox operation failed')
            return {'type': 'ack', 'operation': 'error'}
        raise ValueError('unknown operation')

def read_exact(stream, size):
    result = b''
    while len(result) < size:
        data = stream.read(size - len(result))
        if not data: raise EOFError
        result += data
    return result

def main():
    os.umask(0o077)
    session = Session(os.environ['CORDIAL_WEB_DIR'])
    with (session.directory / '.browser-lock').open('w') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        while True:
            try:
                size, = struct.unpack('@I', read_exact(sys.stdin.buffer, 4))
                if size > LIMIT: raise ValueError('native message too large')
                message = json.loads(read_exact(sys.stdin.buffer, size))
            except EOFError: return
            try:
                response = session.handle(message)
            except (ValueError, KeyError, TypeError, OSError):
                session.counts['rejected'] += 1; session.status('rejected message')
                response = {'type': 'error', 'reason': 'message rejected; no payload logged'}
            data = json.dumps(response).encode()
            sys.stdout.buffer.write(struct.pack('@I', len(data)) + data); sys.stdout.buffer.flush()

if __name__ == '__main__':
    main()
