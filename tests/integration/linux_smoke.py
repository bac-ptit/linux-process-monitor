"""Exercise live Linux parent changes and terminal cleanup on handled signals."""

import ctypes
import os
import pty
import re
import select
import signal
import subprocess
import sys
import termios


def tree_parent(binary, pid):
    output = subprocess.check_output([binary, "--tree"], text=True, timeout=5)
    path = []
    for line in output.splitlines():
        match = re.fullmatch(r"((?:│   |    )*)([├└]── )?.* \((\d+)\)", line)
        if not match:
            continue
        depth = len(match[1]) // 4 + bool(match[2])
        path = path[:depth]
        if int(match[3]) == pid:
            return path[-1] if path else None
        path.append(int(match[3]))
    raise AssertionError(f"PID {pid} was absent from the tree")


def check_reparenting(binary):
    libc = ctypes.CDLL(None, use_errno=True)
    # Set the flag only on this test process, so it adopts and reaps the child.
    if libc.prctl(36, 1, 0, 0, 0) != 0:  # PR_SET_CHILD_SUBREAPER
        raise OSError(ctypes.get_errno(), "prctl(PR_SET_CHILD_SUBREAPER)")
    script = (
        "import subprocess, sys; "
        "child = subprocess.Popen(['sleep', '10'], stdout=subprocess.DEVNULL); "
        "print(child.pid, flush=True); sys.stdin.read(1)"
    )
    child_pid = None
    with subprocess.Popen([sys.executable, "-c", script], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True) as parent:
        try:
            assert select.select([parent.stdout], [], [], 4)[0], "parent did not start"
            child_pid = int(parent.stdout.readline())
            assert tree_parent(binary, child_pid) == parent.pid
            parent.stdin.write("x")
            parent.stdin.flush()
            assert parent.wait(timeout=4) == 0
            assert tree_parent(binary, child_pid) == os.getpid()
        finally:
            if parent.poll() is None:
                parent.kill()
                parent.wait(timeout=4)
            if child_pid is not None:
                try:
                    os.kill(child_pid, signal.SIGTERM)
                except ProcessLookupError:
                    pass
                os.waitpid(child_pid, 0)


def check_signal(binary, interrupt):
    master, slave = pty.openpty()
    try:
        before = termios.tcgetattr(slave)
        with subprocess.Popen([binary, "--watch", "3000"], stdin=slave,
                              stdout=subprocess.DEVNULL, stderr=subprocess.PIPE) as watch:
            try:
                assert select.select([watch.stderr], [], [], 4)[0], "watch did not start"
                assert b"Press q" in watch.stderr.readline()
                assert not termios.tcgetattr(slave)[3] & termios.ICANON
                watch.send_signal(interrupt)
                assert watch.wait(timeout=4) == 0
                assert termios.tcgetattr(slave) == before
            finally:
                if watch.poll() is None:
                    watch.kill()
    finally:
        os.close(master)
        os.close(slave)


if __name__ == "__main__":
    check_reparenting(sys.argv[1])
    for sig in (signal.SIGINT, signal.SIGTERM):
        check_signal(sys.argv[1], sig)
