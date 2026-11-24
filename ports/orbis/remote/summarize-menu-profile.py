#!/usr/bin/env python3
"""Summarise local 0.65 menu logs without reading session or image contents."""
import argparse
import json
from pathlib import Path


def records(path, prefix):
    if not path.is_file():
        raise ValueError(f'Missing measurement log: {path.name}')
    result = []
    for line in path.read_text().splitlines():
        if line.startswith(prefix + ' '):
            result.append({k: int(v) for item in line.split()[1:]
                           if '=' in item for k, v in [item.split('=', 1)]
                           if v.isdecimal()})
    return result


def summarise(directory):
    runtime = directory / 'cordial-menu-profile.log'
    progress = records(runtime, 'MENU_PROGRESS')
    if len(progress) < 2:
        raise ValueError('Need at least two runtime reports')
    first, last = progress[0], progress[-1]
    seconds = (last['at_us'] - first['at_us']) / 1e6
    if seconds <= 0 or last['presentations'] < first['presentations']:
        raise ValueError('Non-monotonic run; split logs at process/display restart')
    network = {}
    for receive, name in ((0, 'sent'), (1, 'received')):
        rows = [r for r in records(runtime, 'MENU_NET') if r['receive'] == receive]
        if len(rows) < 2:
            raise ValueError('Incomplete network reports')
        network[name] = {k: rows[-1][k] - rows[0][k]
                         for k in ('bytes', 'calls', 'call_us', 'errors', 'again')}
    waits = {}
    for row in records(runtime, 'MENU_WAIT'):
        slot = row['slot']
        if slot not in waits:
            waits[slot] = dict(first=row, last=row, longest_active_us=0)
        waits[slot]['last'] = row
        waits[slot]['longest_active_us'] = max(waits[slot]['longest_active_us'], row['active_us'])
    threads = []
    for slot, item in waits.items():
        a, b = item['first'], item['last']
        threads.append(dict(slot=slot, thread=b['thread'], completed=b['completed']-a['completed'],
                            completed_wait_us=b['wait_us']-a['wait_us'],
                            longest_active_us=item['longest_active_us'],
                            last_waker=b.get('last_waker'), wake_at_us=b.get('wake_at_us')))
    frames = records(directory / 'cordial-frame-times.log', 'FRAME_TIMING')
    phases = {}
    for row in frames:
        for k, value in row.items():
            if k.endswith('_us') and not k.startswith('interval_') and k not in ('monotonic_end_us',):
                phases[k] = phases.get(k, 0) + value
    return dict(seconds=seconds, presentations=last['presentations']-first['presentations'],
                input_events=last['input_events']-first['input_events'], network=network,
                waits=sorted(threads, key=lambda t: t['completed_wait_us'], reverse=True),
                frame_reports=len(frames), graphics_frames=sum(r['frames'] for r in frames),
                inclusive_graphics_us=phases,
                limits=['Network totals include all native sockets, not individual images or HTTP request latency.',
                        'Engine image decoding is unobserved; texture_decode measures only port ETC2/S3TC conversion.',
                        'Graphics reports and runtime deltas cover different windows; use timestamps to correlate.',
                        'Nested graphics times overlap; thread waits overlap and are not CPU percentages.',
                        'Last waker identifies the latest notification only; it is not a full event history.'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    args = parser.parse_args()
    print(json.dumps(summarise(args.directory), indent=2))
