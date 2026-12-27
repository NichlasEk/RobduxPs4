#!/usr/bin/env python3
"""Measure complete PS4 presentation windows during recorded DualShock stick holds."""
import argparse
from collections import defaultdict
from itertools import groupby
import json
import math
from pathlib import Path


def records(path, prefix):
    with path.open('rb') as stream:
        for line in stream:
            if line.startswith(prefix) and line.endswith(b'\n'):
                yield {k.decode('ascii'): int(v) for pair in line.split()
                       for k, _, v in [pair.partition(b'=')] if v.lstrip(b'-').isdigit()}


def holds(path, axis):
    start = None
    for event in records(path, b'INPUT native '):
        if event.get('connected') == 0:
            start = None
        if event.get('axis') != axis or 'monotonic_us' not in event:
            continue
        if event.get('active') == 1:
            start = event['monotonic_us']
        elif event.get('active') == 0 and start is not None:
            if event['monotonic_us'] > start:
                yield start, event['monotonic_us']
            start = None


def mode(row):
    return row['frame_pipeline'], row['deferred_flip'], row['async_sync']


def blocks(path):
    previous = None
    for row in records(path, b'FRAME_TIMING '):
        end = row['monotonic_end_us']
        start = end - row['elapsed_us']
        times = [row.get(f'interval_{i}_us', 0) for i in range(30)]
        prev, previous = previous, row
        # Loading images can share the first report. Mode changes drain an
        # image outside the regular swap path. Exclude both boundary reports.
        if not prev or mode(prev) != mode(row):
            continue
        if (row['frames'] != 30 or row['queue_present_calls'] != 30 or
                row['end_frame'] - prev['end_frame'] != 30 or
                row['issued_draws'] < prev['issued_draws'] or
                abs(start - prev['monotonic_end_us']) > 15_000 or
                min(times) <= 0 or sum(times) != row['elapsed_us']):
            continue
        row.update(start=start, times=times, draws=row['issued_draws'] - prev['issued_draws'])
        yield row


def summary(rows):
    times = sorted(t for row in rows for t in row['times'])
    count = len(times)
    total = sum(times)
    pipeline, flip, asynchronous = mode(rows[0])
    result = dict(frame_pipeline=pipeline, deferred_flip=flip, async_sync=asynchronous,
                  frames=count, seconds=total / 1e6, fps=round(count * 1e6 / total, 3),
                  draws_per_frame=round(sum(r['draws'] for r in rows) / count, 3))
    for p in (50, 95, 99):
        result[f'p{p}_ms'] = times[math.ceil(p * count / 100) - 1] / 1000
    for limit in (50, 100):
        result[f'over_{limit}_ms'] = sum(t > limit * 1000 for t in times)
    result['max_ms'] = times[-1] / 1000
    for phase in ('begin', 'wait', 'queue_submit', 'queue_present', 'retire'):
        result[f'{phase}_ms_per_frame'] = round(sum(row[phase + '_us'] for row in rows) / (1000 * count), 3)
    return result


def summarise(timing, events, axis=11, seconds=None):
    rows = list(blocks(timing))
    trials = []
    grouped = defaultdict(list)
    for begin, end in holds(events, axis):
        limit = min(begin + seconds * 1_000_000, end) if seconds else end
        # Exclude camera acceleration and the release boundary. A row is
        # indivisible because the phase counters cover all 30 presentations.
        active = (r for r in rows if begin + 2_000_000 <= r['start']
                  and r['monotonic_end_us'] <= limit - 100_000)
        for key, group in groupby(active, mode):
            sample = list(group)
            grouped[key].extend(sample)
            trials.append(dict(hold_seconds=(end - begin) / 1e6, first_frame=sample[0]['end_frame'] - 29,
                               last_frame=sample[-1]['end_frame'], **summary(sample)))
    return dict(axis=axis, trials=trials, combined=[summary(v) for v in grouped.values()])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('timing', type=Path, help='cordial-runtime-timing.log')
    parser.add_argument('events', type=Path, help='cordial-client-probe.log from the same process')
    parser.add_argument('--axis', type=int, default=11, choices=(0, 11), help='0 for left, 11 for right')
    parser.add_argument('--seconds', type=int, help='limit each hold to its first N seconds, including warm-up')
    args = parser.parse_args()
    if args.seconds is not None and args.seconds <= 2:
        parser.error('Choose a duration longer than the two-second warm-up')
    try:
        report = summarise(args.timing, args.events, args.axis, args.seconds)
    except (OSError, KeyError, ValueError) as error:
        parser.error(f'Cannot read runtime timing and input logs from 1.16 or later ({error})')
    if not report['trials']:
        parser.error('No complete timing blocks inside a recorded stick hold')
    print(json.dumps(report, indent=2))
