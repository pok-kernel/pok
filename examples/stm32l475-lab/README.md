# STM32L475 serial RGB matrix lab

This example ports the [4SE03/4SE07 serial display lab][lab] to POK on the
B-L475E-IOT01A and its DM163 shield. Generate the deployment from
[`model.aadl`](model.aadl) and build from the repository root (choose a
new output directory for the generator):

```sh
cargo build --locked --manifest-path tools/pok-aadl/Cargo.toml
tools/pok-aadl/target/debug/pok-aadl --stm32l475 stm32_lab::lab.arm \
  "$PWD/lab-generated" examples/stm32l475-lab/model.aadl \
  examples/stm32l475-schedule/pok-properties.aadl
meson setup build-lab --cross-file build-aux/cross/b-l475e-iot01a.ini \
  -Dstm32l475_console=rtt -Dpok_examples=stm32l475-lab \
  -Dspar_example=stm32l475-lab -Dspar_output="$PWD/lab-generated"
meson compile -C build-lab
```

The board image is `build-lab/example-stm32l475-lab-pok.elf`. Program it
using the lab's J-Link/SWD workflow; see the [ARM guide][arm] for RTT. The
image runs without a probe. No console traffic is sent to USART1.

Configure the board's serial device (check its path before opening it):

```sh
port=/dev/ttyACM0
stty -F "$port" 38400 raw cs8 -parenb -cstopb -crtscts -ixon -ixoff -echo
cat one_frame.bin > "$port"
```

A frame begins with `0xff` followed by 192 RGB components in row-major
order. Only a complete frame is published, at the start of the next
eight-row scan. The displayed buffer is read-only throughout the scan.
While a completed back buffer awaits the swap, the USART interrupt keeps
receiving into the ring; the parser pauses draining it. Extra bytes after
a complete frame are ignored until the next marker. A UART error or ring
overflow abandons the partial frame and waits for a new marker, leaving
the last complete image intact.

The serial partition publishes activity on an ARINC 653 sampling port.
If the latest sample is absent or older than three seconds, the display
partition requests the moving RGB wave. It leaves the receive framebuffer
intact. A fresh sample switches back at the next scan boundary. Send a marker
to begin a fresh frame. The animation also appears when no host sends
anything after boot. A second sampling port carries only the one-byte wave
phase, derived from system time and published by a dedicated screensaver
partition, independently of UART activity. The display uses the latest valid phase while
idle and holds the last phase if samples stop. TIM2 latches that phase at
the start of a full scan so all eight rows use the same value.

## Deployment

- The unprivileged serial partition parses the wire stream and sends ordered
  batches of up to 32 ordered 4-byte updates through an ARINC 653 FIFO
  queuing port. The display partition receives them and publishes validated
  updates to the framebuffer. Neither partition can call the other's board
  service.
- The AADL model configures the 32-message FIFO and three 32 KiB partitions,
  each with one C entry thread. The 10 ms major frame assigns 5 ms to serial,
  4 ms to display, and 1 ms to the screensaver in SRAM2. The screensaver has
  no board I/O; it publishes a one-byte phase at roughly 64 ms intervals.
  Regenerate the YAML after changing the model and point Meson at the new output.
- A full FIFO makes the sender hold the pending batch until the display
  drains the queue. If the separate USART receive ring overflows in the
  meantime, the parser waits for a new frame marker.
- USART1 and TIM2 remain privileged. TIM2 scans one row every 1.5625 ms,
  or one complete eight-row refresh every 12.5 ms (80 Hz), independently of
  the partition windows. The AADL period is `1562500 ns`; a 2 MHz timer
  counter represents it exactly.
  Spar generates configuration, not the interrupt handlers, driver or parser.
  The row refresh does not depend on either partition window.

## Clock and playback diagnostics

The lab always runs at 80 MHz on the STM32L475, using the PLL fed by the
4 MHz MSI. SysTick, USART1 (38,400 baud), TIM2, and the DM163 delays all
use that system clock. Other STM32L475 examples retain their own clock setup.

The two board IRQs complete outstanding writes before exception return.
During sustained playback the nonblocking APEX FIFO may report full; the
source retries the pending batch in order. The UART has no flow control:
if the independent receive ring fills, the accumulated input is dropped
and parsing resumes at the next marker.

For SWD diagnosis, halt only after the stream and queued work have drained.
`uart_stats` records UART bytes, hardware overruns, other UART errors,
ring rejections, queued bytes discarded, peak ring usage, applied update
count and checksum, then wire checksum and drained-event count/checksum.
The checksums start at zero and use `hash = (hash ^ value) * 16777619`
modulo 2^32, with the packed update as the applied value. The partition
ELFs expose `source_stats` and `destination_stats` (message-component
count, checksum, failure site and error code). Kernel `lab_faults` tracks
recoverable partition faults. Resume the target after reading; unhalted
SWD snapshots may be partial when the CPU is sleeping.

## Verification

The lab requires a QEMU build that models TIM2, the FLASH latency register,
and the clock setup. A TIM2-only build is not sufficient. With a compatible
build, run:

```sh
python3 examples/stm32l475-lab/check-qemu.py /path/to/qemu-system-arm \
  build-lab/example-stm32l475-lab-pok.elf
```

This checks animation before any UART traffic, atomic publication of complete frames,
animation entry and progress after link expiry, retained
image data, and return to serial display on a fresh frame. It does not
check the electrical DM163 interface or establish timing margins.
On the real board, use `one_frame.bin`, `many_frames.bin`, or `final.bin`, check RGB
and row order, and measure row cadence under sustained serial input
(with and without a connected RTT reader).

[lab]: https://4se03.telecom-paris.fr/tp/print.html
[arm]: ../../doc/meson-arm.md
