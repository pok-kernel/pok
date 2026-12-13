#!/usr/bin/env python3
#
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

"""Exercise the lab image using a QEMU with STM32L475 TIM2 support."""

import json
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time


def connect(path):
    client = socket.socket(socket.AF_UNIX)
    client.settimeout(4)
    for _ in range(200):
        try:
            client.connect(str(path))
            return client
        except (FileNotFoundError, ConnectionRefusedError):
            time.sleep(0.01)
    client.close()
    raise RuntimeError(f"QEMU did not open {path}")


def check(qemu, elf, directory):
    symbols = {
        name: int(address, 16)
        for line in subprocess.check_output(
            ["arm-none-eabi-nm", "--defined-only", elf], text=True
        ).splitlines()
        for address, _, name in [line.split()]
    }
    qmp_path = directory / "qmp"
    serial_path = directory / "serial"
    dump = directory / "memory"
    cmd = [
        qemu, "-M", "b-l475e-iot01a", "-display", "none", "-monitor", "none",
        "-S", "-kernel", elf, "-qmp", f"unix:{qmp_path},server=on,wait=off",
        "-serial", f"unix:{serial_path},server=on,wait=off",
    ]
    with subprocess.Popen(cmd) as vm:
        try:
            with connect(qmp_path) as qmp, connect(serial_path) as uart:
                with qmp.makefile("rb") as replies:
                    assert "QMP" in json.loads(replies.readline())

                    def request(command, **arguments):
                        qmp.sendall(json.dumps({
                            "execute": command, "arguments": arguments
                        }).encode() + b"\n")
                        while True:
                            reply = json.loads(replies.readline())
                            if "event" not in reply:
                                assert "return" in reply, reply
                                return reply["return"]

                    def memory(symbol, size):
                        request("pmemsave", val=symbols[symbol], size=size,
                                filename=str(dump))
                        return dump.read_bytes()

                    def number(symbol):
                        return int.from_bytes(memory(symbol, 4), "little")

                    def displayed():
                        request("stop")
                        try:
                            front = number("front_index")
                            return memory("images", 384)[192 * front:192 * (front + 1)]
                        finally:
                            request("cont")

                    def send(data):
                        for byte in data:
                            uart.sendall(bytes([byte]))
                            time.sleep(0.002)

                    def wait_for(predicate, description, timeout=5):
                        deadline = time.monotonic() + timeout
                        while not predicate():
                            assert time.monotonic() < deadline, description
                            time.sleep(0.02)

                    request("qmp_capabilities")
                    request("cont")
                    wait_for(lambda: number("reset_rows") == 0, "TIM2 is not ticking")
                    assert number("link_active") == 0
                    wait_for(lambda: number("saver") == 1, "screensaver never started")
                    boot_phase = number("phase")
                    wait_for(lambda: number("phase") != boot_phase,
                             "animation did not advance before UART traffic")
                    send(bytes([255, 7, 8, 9]))
                    wait_for(lambda: number("link_active") == 1, "UART traffic not detected")
                    assert displayed() == bytes(192), "incomplete frame was displayed"

                    frame = bytes([10, 11, 12]) + bytes(range(3, 192))
                    send(bytes([255]) + frame)
                    wait_for(lambda: displayed() == frame, "full frame mismatch")
                    send(bytes([44, 45, 46, 255, 88, 89]))
                    time.sleep(0.05)
                    assert displayed() == frame, "partial replacement changed the front buffer"
                    replacement = bytes(reversed(frame))
                    send(bytes([255]) + replacement)
                    wait_for(lambda: displayed() == replacement, "replacement frame mismatch")

                    wait_for(lambda: number("saver") == 1, "idle animation never started",
                             timeout=20)
                    assert number("link_active") == 0
                    phase = number("phase")
                    wait_for(lambda: number("phase") != phase, "animation did not advance")
                    assert displayed() == replacement
                    uart.setblocking(False)
                    try:
                        data = uart.recv(1)
                    except BlockingIOError:
                        pass
                    else:
                        raise AssertionError(f"Unexpected serial read: {data!r}")
        finally:
            vm.terminate()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="pok-lab-") as work:
        check(sys.argv[1], sys.argv[2], Path(work))
    print("Boot animation, incremental reception, idle animation and resumption passed")
