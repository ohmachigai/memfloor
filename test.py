import signal
import os
import resource
import subprocess
import tempfile
import time
from pathlib import Path

signal.alarm(65)
binary = Path("fixture-daemon").resolve()


def sample(used):
    tmp = root / "next"
    tmp.write_text(f"MemTotal: 131072 kB\nMemAvailable: {(128-used)*1024} kB\n")
    tmp.replace(root / "fixture")


def rss(proc):
    assert proc.stdout.readline() == b"ready\n"
    status = Path(f"/proc/{proc.pid}/status").read_text()
    return int(status.split("VmRSS:")[1].split()[0])


def limit():
    resource.setrlimit(resource.RLIMIT_AS, (16 << 20, 16 << 20))


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    os.environ["MEMFLOOR_VERBOSE"] = "1"
    sample(8)
    p = subprocess.Popen([binary], cwd=root, stdout=subprocess.PIPE)
    try:
        start = time.monotonic()
        high = rss(p)
        sample(32)
        stable = rss(p)
        sample(80)
        low = rss(p)
        elapsed = time.monotonic() - start
        print("RSS KiB:", high, stable, low, "seconds:", elapsed)
        assert 18 < elapsed < 26
        assert abs(high - stable) < 2048 and high - low > 21000
        (root / "fixture").unlink()
        assert p.wait(timeout=15) == 1
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
    sample(8)
    for i in range(3):
        p = subprocess.Popen([binary], cwd=root, stdout=subprocess.PIPE)
        try:
            assert rss(p) > 21000
        finally:
            p.kill()
            assert p.wait(timeout=5) == -9
    assert subprocess.run([binary], cwd=root, preexec_fn=limit, timeout=5).returncode == 1
