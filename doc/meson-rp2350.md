# RP2350 on Pico 2 and Pico 2 W

POK runs on core 0 in secure Arm Cortex-M33 mode; core 1 stays parked.
The port uses the board's 12 MHz crystal directly, runs the kernel from
flash and loads partitions into SRAM. Each of the up to three partitions
has one thread and a 32 KiB slot: 16 KiB read-only executable code and
16 KiB read/write, execute-never data and stack. This target does not
support Hazard3, Wi-Fi, USB console, or generated deployments.

## Build and run the smoke test

Install Meson, Ninja, Python 3 with PyYAML, and GNU Arm Embedded GCC and
binutils. No Pico SDK is needed.

```sh
meson setup build-pico2 --cross-file build-aux/cross/pico2.ini
meson compile -C build-pico2
```

Hold BOOTSEL while plugging in the board (or resetting it), then copy
`build-pico2/rp2350-schedule-pok.uf2` to the `RP2350` drive. This writes
the firmware to flash.

For logs, connect a 3.3 V serial adapter: Pico GP0 (pin 1) to adapter RX,
GND to GND, and optionally GP1 (pin 2) to adapter TX. Use 115200 baud,
8N1. Start logging before copying the UF2. The expected sequence is:

```text
[rp2350] A
[rp2350] B
POK fault: partition MPU data
[rp2350] A resumed
[rp2350] B restarted cold; PASS
```

B attempts a direct read of A's data, then checks that its initialized
and zero-initialized data were restored when it runs in its next slot.
On success it calls its permitted shutdown syscall. On this board,
shutdown returns to BOOTSEL with **only the mass-storage interface**
enabled. On Linux, compare the board's entries in `lsusb -t` before and
after flashing: ordinary BOOTSEL exposes both mass storage and the
vendor-specific PICOBOOT interface. Merely seeing an `RP2350` drive
reappear does not distinguish success from a failed boot.

## Runtime test in CI

QEMU does not model the Pico 2. CI therefore builds a separate ELF for
QEMU's Cortex-M33 MPS2 AN521 machine. It uses the same reset and exception
handlers, linker layout, scheduler, MPU configuration, and partitions,
but substitutes AN521's clock rate and semihosting for UART and BOOTSEL.
The test requires the exact trace above and a successful semihosting
exit. It does not test the RP2350 peripherals or Boot ROM.

```sh
meson setup build-pico2-qemu --cross-file build-aux/cross/pico2.ini -Drp2350_qemu=true
meson test -C build-pico2-qemu --print-errorlogs rp2350-schedule-qemu
```

CI also builds the real Pico 2 UF2 separately.
