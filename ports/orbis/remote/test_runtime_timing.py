"""Synthetic timestamps for the Orbis runtime timing report."""
from pathlib import Path
import runpy
import tempfile
import unittest

summarise = runpy.run_path(str(Path(__file__).with_name('summarize-runtime-timing.py')))['summarise']


class RuntimeTiming(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.timing = Path(directory.name) / 'timing'
        self.events = Path(directory.name) / 'events'
        self.end = 0
        self.frames = 0

    def append(self, duration=40_000, flip=0, **changes):
        self.end += 30 * duration
        self.frames += 30
        row = dict(frames=30, end_frame=self.frames, elapsed_us=duration * 30,
                   monotonic_end_us=self.end, frame_pipeline=0, deferred_flip=flip, async_sync=0,
                   queue_present_calls=30, issued_draws=self.frames * 200, begin_us=30,
                   wait_us=60_000, queue_submit_us=30, queue_present_us=300_000, retire_us=60)
        row.update({f'interval_{i}_us': duration for i in range(30)})
        row.update(changes)
        with self.timing.open('a') as f:
            f.write('FRAME_TIMING ' + ' '.join(f'{k}={v}' for k, v in row.items()) + '\n')

    def test_compare(self):
        self.events.write_text('INPUT native axis=11 active=1 monotonic_us=0\n'
                               'INPUT native axis=11 active=0 monotonic_us=9900000\n')
        self.append(queue_present_calls=170)
        self.append()  # Crosses the warm-up boundary.
        self.append()
        self.append(60_000)
        self.append(flip=1)
        self.append(50_000, flip=1)
        self.append(60_000, flip=1)  # Crosses the release boundary.
        report = summarise(self.timing, self.events)
        a, b = report['combined']
        self.assertEqual(len(report['trials']), 2)
        self.assertEqual((a['frames'], a['fps'], a['draws_per_frame']), (60, 20, 200))
        self.assertEqual((a['p50_ms'], a['p95_ms'], a['over_50_ms']), (40, 60, 30))
        self.assertEqual((b['frames'], b['deferred_flip'], b['wait_ms_per_frame']), (30, 1, 2))
        limited = summarise(self.timing, self.events, seconds=5)
        self.assertEqual(len(limited['combined']), 1)
        self.assertEqual(limited['combined'][0]['frames'], 30)

    def test_reject_incomplete(self):
        self.events.write_text('INPUT native axis=11 active=1 monotonic_us=0\n'
                               'INPUT native axis=11 active=0 monotonic_us=10000000\n')
        self.append()
        self.append()
        self.append(interval_29_us=0)
        self.append(elapsed_us=10)
        self.append(queue_present_calls=31)
        with self.timing.open('a') as f:
            f.write('FRAME_TIMING end_frame=180')
        self.assertEqual(summarise(self.timing, self.events)['trials'], [])

    def test_disconnect(self):
        for _ in range(5):
            self.append()
        self.events.write_text('INPUT native axis=11 active=1 monotonic_us=0\n'
                               'INPUT native connected=0\nINPUT native connected=1\n'
                               'INPUT native axis=11 active=0 monotonic_us=10000000\n'
                               'INPUT native axis=11 active=1 monotonic_us=11000000\n')
        self.assertEqual(summarise(self.timing, self.events)['trials'], [])


if __name__ == '__main__':
    unittest.main()
