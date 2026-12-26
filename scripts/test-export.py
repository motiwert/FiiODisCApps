"""Check duration, independent channel pitch and encoding using a diagnostic tone."""
import array
import subprocess
import sys

for filename in sys.argv[1:]:
    import re
    match = re.search(r"([+-]\d+(?:\.\d+)?)x(\d+)%\.mp3$", filename)
    assert match, filename
    pitch, tempo = float(match[1]), int(match[2])
    samples = array.array("f")
    samples.frombytes(subprocess.check_output(
        ["ffmpeg", "-v", "error", "-i", filename, "-f", "f32le", "-acodec", "pcm_f32le", "-"]))
    expected_frames = round(44100 * 300 / tempo)
    assert len(samples) == 2 * expected_frames, (filename, len(samples))
    # Exclude both ends to avoid edge fades, including on short 4x exports.
    a, b = expected_frames // 5, expected_frames - expected_frames // 5
    for c, fundamental in enumerate((440, 660)):
        y = samples[2*a+c:2*b:2]
        crossings = sum(y[i-1] <= 0 < y[i] for i in range(1, len(y)))
        measured = crossings * 44100 / len(y)
        expected = fundamental * 2**(pitch/12)
        assert abs(measured - expected) < 5, (filename, measured, expected)
        assert max(map(abs, y)) < 1.01
        print(f"{filename}: channel {c}: {measured:.1f} Hz (target {expected:.1f} Hz)")
    print(f"Decoded {expected_frames/44100:.3f} seconds, independent stereo pitch verified")
