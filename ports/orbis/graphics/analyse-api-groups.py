#!/usr/bin/env python3
"""Summarise control-client measurement JSON; reject broken API partitions."""
import json
import sys
from pathlib import Path

GROUPS = ('draw', 'buffer', 'uniform', 'texture', 'sync', 'other')


def summarise(path):
    data = json.loads(Path(path).read_text())
    rows = [r for r in data['accepted'] if not r['readback_calls']
            and not r['present_trace_errors'] and not r['fence_status_errors']]
    if not rows:
        raise ValueError('no complete non-readback windows')
    for r in rows:
        for suffix in ('us', 'calls'):
            if sum(r[f'api_{g}_{suffix}'] for g in GROUPS) != r[f'gl_{suffix}']:
                raise ValueError(f'API partition mismatch at frame {r["end_frame"]}')
        if not r['api_timing'] and r['gl_us']:
            raise ValueError('count-only window contains timed API work')
    policy_keys = ('api_timing', 'upload_pages_transient', 'gpu_packed',
                   'texture_extended', 'pack_typed', 'pack_unorm8', 'uniform_detail')
    policies = {k: rows[0][k] for k in policy_keys}
    if any(r[k] != v for r in rows for k, v in policies.items()):
        raise ValueError('mixed policy windows; exclude transition records first')
    frames = sum(r['frames'] for r in rows)
    result = dict(file=str(path), frames=frames, input_hz=data['input_hz'],
                  fps=frames * 1e6 / sum(r['elapsed_us'] for r in rows), **policies)
    for name in ('gl', *(f'api_{g}' for g in GROUPS), 'draw', 'wait', 'pack',
                 'uniforms', 'texture', 'buffer_map', 'buffer_unmap', 'present'):
        result[name + '_ms'] = sum(r[name + '_us'] for r in rows) / frames / 1000
        result[name + '_calls_per_frame'] = sum(r[name + '_calls'] for r in rows) / frames
    return result


if __name__ == '__main__':
    print(json.dumps([summarise(path) for path in sys.argv[1:]], indent=2))
