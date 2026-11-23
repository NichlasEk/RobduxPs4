"""Original Robdux menu loop, synthesized as 48 kHz stereo signed 16-bit PCM."""
import array
import math


def render(path):
    rate = 48000
    step_samples = 6000  # Sixteenth notes at 120 BPM.
    melody = [76, 0, 79, 83, 81, 79, 76, 74, 72, 0, 76, 79, 78, 76, 74, 71]
    roots = [40, 36, 43, 38]
    samples = array.array('h')
    noise = 0x13579BDF
    for step in range(128):
        root = roots[(step // 32) % 4]
        note = melody[step % 16]
        lead_hz = 440 * 2 ** ((note - 69) / 12) if note else 0
        bass_hz = 440 * 2 ** ((root - 69) / 12)
        arp_note = root + 24 + [0, 3, 7, 12][step % 4]
        arp_hz = 440 * 2 ** ((arp_note - 69) / 12)
        for frame in range(step_samples):
            time = frame / rate
            position = step * step_samples + frame
            absolute = position / rate
            envelope = min(1, frame / 96) * min(1, (step_samples - frame) / 240)
            pulse = (1 if (absolute * lead_hz) % 1 < .25 else -1) if note else 0
            bass = 1 - 4 * abs((absolute * bass_hz) % 1 - .5)
            arp = 1 if (absolute * arp_hz) % 1 < .5 else -1
            noise ^= (noise << 13) & 0xffffffff
            noise ^= noise >> 17
            noise ^= (noise << 5) & 0xffffffff
            hiss = (noise & 65535) / 32768 - 1
            drums = hiss * math.exp(-time * 110) * .045
            if step % 4 == 0:
                drums += math.sin(2 * math.pi * (55 * time + .9 * (1 - math.exp(-time * 35)))) * math.exp(-time * 30) * .2
            if step % 8 == 4:
                drums += hiss * math.exp(-time * 32) * .12
            lead = pulse * envelope * .085
            backing = bass * envelope * .10 + drums
            left = backing + lead + arp * envelope * .025
            right = backing + lead * .8 + arp * envelope * .04
            samples.extend((int(left * 32767), int(right * 32767)))
    import sys
    if sys.byteorder != 'little':
        samples.byteswap()
    path.write_bytes(samples.tobytes())
