#                               POK header
#
# The following file is a part of the POK project. Any modification should
# be made according to the POK licence. You CANNOT use this file or a part
# of a file for your own project.
#
# For more information on the POK licence, please see our LICENCE FILE
#
# Please follow the coding guidelines described in doc/CODING_GUIDELINES
#
#                                      Copyright (c) 2026 POK team

"""Preserve the PReP smoke-test cutoff and diagnose a missing serial marker."""

import json
from pathlib import Path
import socket
import subprocess
import sys
import tempfile


def diagnostics(pid, monitor):
    print("PReP timeout diagnostics:", file=sys.stderr)
    paths = [Path(p) for p in ("/proc/pressure/cpu",
                              "/sys/fs/cgroup/cpu.max",
                              "/sys/fs/cgroup/cpu.stat")]
    for task in sorted(Path(f"/proc/{pid}/task").glob("*")):
        paths.extend((task / "comm", task / "schedstat", task / "wchan"))
    for path in paths:
        try:
            print(f"{path}: {path.read_text().strip()}", file=sys.stderr)
        except OSError as error:
            print(f"{path}: {error}", file=sys.stderr)
    try:
        # A local socket in a private directory; no network listener.
        with socket.socket(socket.AF_UNIX) as sock:
            sock.settimeout(0.5)
            sock.connect(str(monitor))
            with sock.makefile("rwb") as stream:
                json.loads(stream.readline())  # QMP greeting
                for request in (
                    {"execute": "qmp_capabilities"},
                    {"execute": "human-monitor-command",
                     "arguments": {"command-line": "info registers"}},
                ):
                    stream.write(json.dumps(request).encode() + b"\n")
                    stream.flush()
                    while True:
                        response = json.loads(stream.readline())
                        if "return" in response or "error" in response:
                            break
                    if "error" in response:
                        raise ValueError(response["error"])
                print(response["return"], file=sys.stderr)
    except (OSError, ValueError) as error:
        print(f"QMP register capture unavailable: {error}", file=sys.stderr)


def main():
    log, expected, *command = sys.argv[1:]
    with tempfile.TemporaryDirectory(prefix="pok-prep-", dir="/tmp") as tmp:
        monitor = Path(tmp) / "qmp"
        with open(log, "wb") as output:
            proc = subprocess.Popen(
                command + ["-qmp", f"unix:{monitor},server=on,wait=off"],
                stdout=output, stderr=subprocess.STDOUT,
            )
            try:
                status = proc.wait(timeout=10)
                return status if status >= 0 else 128 - status
            except subprocess.TimeoutExpired:
                if expected.encode() not in Path(log).read_bytes().splitlines():
                    print(f"Serial marker absent at 10s: {expected!r}", file=sys.stderr)
                    diagnostics(proc.pid, monitor)
                    return 1
                return 124
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=1)
                    except subprocess.TimeoutExpired:
                        proc.kill()
                        proc.wait()


if __name__ == "__main__":
    sys.exit(main())
