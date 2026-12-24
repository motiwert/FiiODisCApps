"""Check length, independent channel pitch and encoding using a diagnostic tone."""
import array
import subprocess
import sys
import math
samples = array.array("f")
samples.frombytes(subprocess.check_output(
    ["ffmpeg", "-v", "error", "-i", sys.argv[1], "-f", "f32le", "-acodec", "pcm_f32le", "-"]))
assert len(samples) == 2 * 176400, len(samples)
for c, fundamental in enumerate((440, 660)):
    y = samples[2*44100+c:2*132300:2]
    crossings = sum(y[i-1] <= 0 < y[i] for i in range(1, len(y)))
    measured = crossings / 2
    expected = fundamental * 2**(2/12)
    assert abs(measured - expected) < 5, (measured, expected)
    assert max(map(abs, y)) < 1.01
    print(f"Channel {c}: {measured:.1f} Hz (target {expected:.1f} Hz)")
print("Decoded 4.000 seconds, independent stereo pitch transformation verified")
