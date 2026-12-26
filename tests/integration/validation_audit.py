"""Run bounded Linux differential, syscall fault and resource checks."""

import os
from pathlib import Path
import pty
import re
import subprocess
import sys
import tempfile
import termios
import time

from linux_smoke import tree_parent


def differential(binary):
    child = subprocess.Popen(["/bin/sh", "-c", "read line"], stdin=subprocess.PIPE)
    try:
        expected = subprocess.check_output(
            ["ps", "-p", str(child.pid), "-o", "ppid=,comm="], text=True, timeout=4
        ).split(maxsplit=1)
        assert tree_parent(binary, child.pid) == int(expected[0])
        assert expected[1].strip() == "sh", expected
        child.stdin.write(b"exit\n")
        child.stdin.flush()
        deadline = time.monotonic() + 3
        while os.waitid(os.P_PID, child.pid, os.WEXITED | os.WNOWAIT | os.WNOHANG) is None:
            assert time.monotonic() < deadline, "child did not exit"
            time.sleep(0.01)
        state = subprocess.check_output(
            ["ps", "-p", str(child.pid), "-o", "stat="], text=True, timeout=4
        ).strip()
        output = subprocess.check_output([binary], text=True, timeout=5)
        assert state.startswith("Z"), state
        assert re.search(rf"^PID: {child.pid}\nName: sh\nState: Z$", output, re.M)
        assert child.wait(timeout=3) == 0
        output = subprocess.check_output([binary, "--tree"], text=True, timeout=5)
        assert not re.search(rf" \({child.pid}\)$", output, re.M)
        print("ps differential: fork/exec, PPID, zombie state and disappearance passed")
    finally:
        if child.poll() is None:
            child.kill()
        child.wait(timeout=3)


def injected_faults(binary):
    for call, ordinal, diagnostic, expected_code in (
        ("getdents64", 1, b"Could not enumerate /proc", 0),
        ("getdents64", 2, b"Partial PID enumeration", 0),
        ("poll", 1, b"Could not read watch input", 1),
    ):
        master, slave = pty.openpty()
        try:
            original = termios.tcgetattr(slave)
            with tempfile.TemporaryFile() as logs:
                command = ["strace", "-o", f"/proc/self/fd/{logs.fileno()}", "-e",
                           f"inject={call}:error=EIO:when={ordinal}", binary, "--watch", "100"]
                if call != "poll":
                    os.write(master, b"q\n")
                result = subprocess.run(command, stdin=slave, stdout=subprocess.DEVNULL,
                                        stderr=subprocess.PIPE, pass_fds=(logs.fileno(),), timeout=5)
                assert result.returncode == expected_code, result.stderr
                assert diagnostic in result.stderr, result.stderr
                logs.seek(0)
                assert b"(INJECTED)" in logs.read()
            # The guard must restore terminal settings even when polling fails.
            assert termios.tcgetattr(slave) == original
            print(f"strace injected {call} #{ordinal}: diagnostic, exit and terminal restore passed")
        finally:
            os.close(master)
            os.close(slave)


def bounded_soak(binary):
    with tempfile.TemporaryFile() as output, subprocess.Popen(
        [binary, "--watch", "80"], stdin=subprocess.PIPE, stdout=output,
        stderr=subprocess.DEVNULL
    ) as watch:
        try:
            proc = Path("/proc") / str(watch.pid)
            observations = []
            spawned = 0
            start = time.monotonic()
            while time.monotonic() - start < 8:
                children = [subprocess.Popen(["/bin/true"]) for _ in range(4)]
                for child in children:
                    assert child.wait(timeout=2) == 0
                spawned += len(children)
                if len(observations) <= (time.monotonic() - start) * 5:
                    status = (proc / "status").read_text()
                    rss = int(re.search(r"^VmRSS:\s+(\d+)", status, re.M)[1])
                    observations.append((rss, len(list((proc / "fd").iterdir()))))
                time.sleep(0.025)
            watch.stdin.write(b"q")
            watch.stdin.flush()
            assert watch.wait(timeout=4) == 0
            output.seek(0)
            reports = sum(line == f"PID: {watch.pid}\n".encode() for line in output)
            assert reports >= 5, reports
            rss, fds = zip(*observations)
            print(f"8 s soak: {spawned} short-lived children, {reports} sampled reports, "
                  f"{len(rss)} observations; RSS {min(rss)}–{max(rss)} KiB; "
                  f"open FDs {min(fds)}–{max(fds)}")
        finally:
            if watch.poll() is None:
                watch.kill()


def full_output_device(binary):
    master, slave = pty.openpty()
    try:
        original = termios.tcgetattr(slave)
        with open("/dev/full", "wb") as full:
            result = subprocess.run([binary, "--watch", "100"], stdin=slave, stdout=full,
                                    stderr=subprocess.PIPE, timeout=5)
        assert result.returncode == 1, result.stderr
        assert b"report" in result.stderr or b"procmon:" in result.stderr, result.stderr
        assert termios.tcgetattr(slave) == original
        print("/dev/full: output error propagated and terminal settings restored")
    finally:
        os.close(master)
        os.close(slave)


if __name__ == "__main__":
    differential(sys.argv[1])
    injected_faults(sys.argv[1])
    full_output_device(sys.argv[1])
    bounded_soak(sys.argv[1])
