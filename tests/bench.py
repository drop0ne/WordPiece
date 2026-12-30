"""Run a fixed, independently labeled subword workload."""
from pathlib import Path
from statistics import median
import subprocess
import sys
from time import perf_counter

root = Path(__file__).resolve().parents[1]
data = "playing café 世界 unfairly xx\n".encode() * 30000
expected = b" ".join([b"1 2 8 9 10 5 6 7 0"] * 30000) + b"\n"
print(f"{len(data)} input bytes, {9 * 30000} IDs")
for name, command in [
    ("C", [root / "build/wordpiece-c"]),
    ("C++", [root / "build/wordpiece-cpp"]),
    ("Python", [sys.executable, root / "python/wordpiece_cli.py"]),
]:
    times = []
    for _ in range(3):
        start = perf_counter()
        p = subprocess.run(command + ["--ids", root / "examples/vocab.txt"],
                           input=data, capture_output=True, check=True, timeout=120)
        times.append(perf_counter() - start)
        if p.stdout != expected or p.stderr:
            raise AssertionError(name)
    seconds = median(times)
    print(f"{name} median {seconds:.4f} s, {9 * 30000 / seconds:.0f} IDs/s")
