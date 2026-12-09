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

"""Check an integer sent by one POK guest arrives at the other over NE2000."""
import re
import subprocess
import sys
import tempfile
import time
from contextlib import ExitStack
from pathlib import Path


def main():
    qemu, sender, receiver = sys.argv[1:]
    with tempfile.TemporaryDirectory(prefix="pok-net-", dir="/tmp") as tmp, ExitStack() as cleanup:
        socket = Path(tmp) / "lan"

        def boot(image, server, mac, log):
            path = Path(tmp) / log
            with path.open("wb") as fd:
                proc = subprocess.Popen(
                    [qemu, "-accel", "tcg", "-icount", "shift=3", "-m", "256",
                     "-display", "none", "-monitor", "none", "-serial", "stdio",
                     "-nic", "none", "-no-reboot", "-kernel", image,
                     "-netdev", f"stream,id=lan,addr.type=unix,addr.path={socket},server={server}",
                     "-device", f"ne2k_pci,netdev=lan,mac={mac}"],
                    stdout=fd, stderr=subprocess.STDOUT,
                )

            def stop():
                if proc.poll() is None:
                    proc.kill()
                proc.wait()

            cleanup.callback(stop)
            return proc, path

        rx, rxlog = boot(receiver, "on", "00:0f:fe:5f:7b:2f", "receiver.log")
        deadline = time.monotonic() + 70
        while not socket.exists() and rx.poll() is None and time.monotonic() < deadline:
            time.sleep(0.05)
        if not socket.exists():
            sys.exit(rxlog.read_text(errors="replace") + "\nReceiver did not open the QEMU link")
        tx, txlog = boot(sender, "off", "00:1f:c6:bf:74:06", "sender.log")
        while rx.poll() is None and tx.poll() is None and time.monotonic() < deadline:
            sent = set(re.findall(r"^Sen[dt] value ([1-9]\d*)$", txlog.read_text(errors="replace"), re.M))
            received = set(re.findall(r"^Received? value ([1-9]\d*)$", rxlog.read_text(errors="replace"), re.M))
            if sent & received:
                value = min(map(int, sent & received))
                print(f"Verified payload {value} over the QEMU NE2000 link")
                return
            time.sleep(0.2)
        for log in (txlog, rxlog):
            print(f"--- {log.name} (tail) ---", file=sys.stderr)
            print(log.read_text(errors="replace")[-8000:], file=sys.stderr)
        sys.exit("No matching nonzero payload reached the receiving partition")


if __name__ == "__main__":
    main()
