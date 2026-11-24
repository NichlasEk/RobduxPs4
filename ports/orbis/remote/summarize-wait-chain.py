#!/usr/bin/env python3
"""Summarize bounded platform wait events, never account or image contents."""
import argparse
import json
from pathlib import Path


def records(path, prefix):
    rows = []
    for line in path.read_text().splitlines():
        if line.startswith(prefix + ' '):
            rows.append({k: int(v) for token in line.split()[1:]
                         if '=' in token for k, v in [token.split('=', 1)]
                         if v.isdecimal()})
    return rows


def summarize(path):
    chains = []
    for row in records(path, 'MENU_WAIT_CHAIN'):
        start, wake, end = row['start_us'], row['wake_us'], row['return_us']
        if end < start or (wake and not start <= wake <= end):
            raise ValueError('Invalid wait event timestamp ordering')
        chains.append(dict(row, total_us=end-start,
                           before_signal_us=wake-start if wake else None,
                           after_signal_us=end-wake if wake else None))
    threads = {}
    for row in records(path, 'MENU_THREAD'):
        tid = row['tid']
        if tid not in threads:
            threads[tid] = dict(first=row, last=row)
        threads[tid]['last'] = row
    thread_deltas = []
    for tid, pair in threads.items():
        a, b = pair['first'], pair['last']
        thread_deltas.append(dict(tid=tid, seconds=(b['at_us']-a['at_us'])/1e6,
            **{key: b[key]-a[key] for key in ('read_calls', 'read_bytes', 'read_us',
                'net_calls', 'net_us', 'alloc_samples', 'alloc_wait_us', 'alloc_hold_us')}))
    status = records(path, 'MENU_CHAIN_STATUS')
    return dict(events=len(chains), dropped=status[-1]['dropped'] if status else None,
        longest=sorted(chains, key=lambda row: row['total_us'], reverse=True)[:30],
        threads=thread_deltas,
        limits=['Only waits >=100 ms or signal-to-return >=5 ms produce completed events.',
                'Signal-to-return includes native scheduling AND mutex reacquisition.',
                'No signal means unnotified completion, not necessarily timeout.',
                'File counters cover wrapped non-socket reads, including pipes; not all disk I/O.',
                'Allocator timings are actual samples (one in 256 outer lock entries), not CPU totals.',
                'A blocked producer may be absent until it reaches an observed boundary.',
                'Compare per-thread counters at matching timestamps, not unrelated whole-run totals.'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    args = parser.parse_args()
    print(json.dumps(summarize(args.log), indent=2))
