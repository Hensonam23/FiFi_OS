import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time

runner = sys.argv[1]


def run(command, seconds=3):
    return subprocess.run([runner, str(seconds), command], capture_output=True,
                          timeout=seconds + 4, check=True).stdout


def stopped(pid):
    try:
        return Path(f"/proc/{pid}/stat").read_text().split()[2] == "Z"
    except FileNotFoundError:
        return True


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    inherited = subprocess.run([runner, "2", "exit 7"], capture_output=True,
                               timeout=4, check=True,
                               preexec_fn=lambda: signal.signal(signal.SIGCHLD, signal.SIG_IGN))
    assert b"exit_status=7" in inherited.stdout
    result = run("exit 42")
    assert b"exit_status=42" in result
    result = run("yes output | head -c 1000000")
    assert len(result) < 4000 and b"Output truncated" in result
    large = root / "large"
    assert b"exit_status=0" in run(f"dd if=/dev/zero of='{large}' bs=1M count=8 2>/dev/null")
    assert large.stat().st_size == 8 * 1024 * 1024
    # Capturing stdout must not impose a file-size limit on legitimate work.
    result = run(r"printf '\033[31mhello 日本語 😀\377'")
    text = result.decode("utf-8")
    assert "日本語 😀" in text and "\\x1b[31m" in text and "\\xff" in text
    result = run("printf '%s' '" + "😀" * 1000 + "'")
    result.decode("utf-8")  # Even a truncated multibyte sequence remains valid text.

    pidfile = root / "child"
    result = run(f"sleep 30 & echo $! > '{pidfile}'; wait", seconds=1)
    assert b"exit_status=124" in result and b"timed out" in result
    assert stopped(int(pidfile.read_text()))
    pidfile.unlink()
    result = run(f"sh -c 'trap \"\" TERM; exec sleep 30' >/dev/null 2>&1 & "
                 f"echo $! > '{pidfile}'; wait", seconds=1)
    assert b"exit_status=124" in result
    assert stopped(int(pidfile.read_text()))
    pidfile.unlink()
    process = subprocess.Popen([runner, "20", f"sleep 30 & echo $! > '{pidfile}'; wait"],
                               stdout=subprocess.PIPE)
    for _ in range(100):
        if pidfile.exists() and pidfile.read_text().strip():
            break
        time.sleep(0.01)
    process.send_signal(signal.SIGINT)
    result = process.communicate(timeout=4)[0]
    assert b"exit_status=130" in result and b"cancelled" in result
    assert stopped(int(pidfile.read_text()))
    for invalid in ("0", "301", "bad"):
        assert subprocess.run([runner, invalid, "exit 0"]).returncode == 2

print("[agent-runner-test] output bounds, normal file access, Unicode, exit status, timeout and child cancellation PASS")
