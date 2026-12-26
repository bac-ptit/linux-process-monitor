"""Exercise live polling through a pseudo-terminal without using the host terminal."""

import os
import pty
import re
import select
import subprocess
import sys
import termios
import time


def wait_for_output(process, pattern):
    """Read the watch output until the expected lines arrive."""
    deadline = time.monotonic() + 3
    output = bytearray()
    while (remaining := deadline - time.monotonic()) > 0:
        ready, _, _ = select.select([process.stdout], [], [], remaining)
        if not ready:
            break
        block = os.read(process.stdout.fileno(), 65536)
        if not block:
            break
        output.extend(block)
        if re.search(pattern, output, re.MULTILINE):
            return
    raise AssertionError(f"Expected {pattern!r} in watch output")


def check_watch(executable):
    master, slave = pty.openpty()
    try:
        original_mode = termios.tcgetattr(slave)
        with subprocess.Popen(
            [executable, "--watch", "80"],
            stdin=slave,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
        ) as watch:
            try:
                wait_for_output(
                    watch,
                    rb"^PID: " + str(watch.pid).encode()
                    + rb"\n(?:[^\n]*\n){3}CPU usage: N/A\n",
                )
                assert not termios.tcgetattr(slave)[3] & termios.ICANON

                with subprocess.Popen(
                    [sys.executable, "-c", "import time; time.sleep(30)"]
                ) as observed:
                    try:
                        pid = str(observed.pid).encode()
                        wait_for_output(watch, rb"^Watch: PID " + pid + rb" newly observed")
                    finally:
                        if observed.poll() is None:
                            observed.terminate()
                wait_for_output(watch, rb"^Watch: PID " + pid + rb" no longer observed")

                os.write(master, b"q")
                watch.communicate(timeout=3)
                assert watch.returncode == 0
                assert termios.tcgetattr(slave) == original_mode
            finally:
                if watch.poll() is None:
                    watch.kill()
    finally:
        os.close(slave)
        os.close(master)


if __name__ == "__main__":
    binary = sys.argv[1]
    for interval in ("0", "-1", "abc", "2147483648"):
        result = subprocess.run([binary, "--watch", interval], capture_output=True, timeout=3)
        assert result.returncode == 1, f"Accepted invalid interval: {interval}"
    check_watch(binary)
