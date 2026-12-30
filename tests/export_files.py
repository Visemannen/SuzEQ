"""Exercise the actual WAV command without touching a user's export or audio device."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import wave

from run import OUT, ROOT, check


def main():
    exe = OUT / "plugin/Release/SuzEQChecks.exe"
    with TemporaryDirectory(dir=OUT) as directory:
        path = Path(directory) / "Test bounce.wav"

        def verify(expected, message):
            before = path.read_bytes()
            result = subprocess.run([exe, "--check-export", path], cwd=ROOT, timeout=15,
                                    capture_output=True, text=True)
            check(result.returncode == expected and message in result.stdout + result.stderr,
                  f"WAV review expected {expected} {message}, got {result}")
            check(before == path.read_bytes(), "review modified the export")

        count = 0
        for rate in (44100, 48000, 96000, 192000):
            for channels in (1, 2):
                sound = b"\x20\x00" + bytes(2 * (channels - 1))
                silence = bytes(2 * channels)
                for length, expected in ((0, 0), (rate // 10 - 1, 0), (rate // 10, 2)):
                    with wave.open(str(path), "wb") as file:
                        file.setparams((channels, 2, rate, 0, "NONE", ""))
                        # The gap crosses read boundaries. In stereo the right track
                        # alone is silent all the way through.
                        file.writeframes(sound * 4095 + silence * length + sound * 9)
                    verify(expected, "REVIEW" if expected else "No long digital silence")
                    count += 1
                with wave.open(str(path), "wb") as file:
                    file.setparams((channels, 2, rate, 0, "NONE", ""))
                    file.writeframes(silence * 32)
                verify(2, "REVIEW")
                count += 1
        path.write_bytes(b"Invalid WAV")
        verify(1, "Expected non-empty mono or stereo WAV")
        print(f"PASS {count} WAV files and invalid input, mono/stereo, 100 ms boundary, unchanged bytes")


if __name__ == "__main__":
    main()
