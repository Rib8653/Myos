#!/usr/bin/env python3
"""Check a WAV file QEMU recorded from RibOS's sound card:
tools/check-wav.py <file.wav> <expected Hz>
Passes if there is sound (not just silence) and the first loud stretch's
strongest frequency is within 3% of the expected one."""
import math
import struct
import sys
import wave

path, want = sys.argv[1], float(sys.argv[2])
w = wave.open(path)
rate, n = w.getframerate(), w.getnframes()
data = w.readframes(n)
samples = struct.unpack("<%dh" % (len(data) // 2), data)[0::w.getnchannels()]
block = rate // 10
peaks = [max(abs(x) for x in samples[i:i + block]) for i in range(0, len(samples) - block, block)]
loud = [i for i, p in enumerate(peaks) if p > 1000]
if not loud:
    sys.exit("FAILED: the recording is silent")
seg = samples[loud[0] * block + block // 2:][:4096]


def strength(f):
    re = sum(v * math.cos(2 * math.pi * f * k / rate) for k, v in enumerate(seg))
    im = sum(v * math.sin(2 * math.pi * f * k / rate) for k, v in enumerate(seg))
    return re * re + im * im


best = max(range(100, 2000, 2), key=strength)
print("sound for %.1f s of %.1f s, loudest frequency at first %d Hz (expected %.0f)"
      % (len(loud) / 10, n / rate, best, want))
if abs(best - want) > want * 0.03:
    sys.exit("FAILED: wrong frequency")
print("PASSED: RibOS played sound through HD Audio")
