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
order. Components update the live image individually; excess bytes are
ignored until the next marker. UART errors abandon the current frame
without undoing earlier updates. A full input queue discards the queued
data and makes the parser wait for a fresh marker.

After three seconds with no USART traffic, the matrix switches at a scan
boundary to a moving RGB wave. It leaves the receive framebuffer intact.
After an activity message reaches the display partition, the next full scan
switches back to that buffer; send a marker
to begin a fresh frame. The animation also appears when no host sends
anything after boot.

## Deployment

- The unprivileged serial partition parses the wire stream and sends ordered
  batches of up to 32 ordered 4-byte updates (or activity notifications) through an ARINC 653 FIFO
  queuing port. The display partition receives them and publishes validated
  updates to the framebuffer. Neither partition can call the other's board
  service.
- The AADL model configures the 32-message FIFO and two 32 KiB partitions,
  each with one C entry thread and a 5 ms slot. Regenerate the YAML after
  changing the model and point Meson at the new output.
- A full FIFO makes the sender hold the pending batch until the display
  drains the queue. If the separate USART receive ring overflows in the
  meantime, the parser waits for a new frame marker.
- USART1 and TIM2 remain privileged. TIM2 scans every 2 ms (nominally
  62.5 complete scans/s) independently of both partition windows.
- Spar does not generate the USART or TIM2 handlers, the shield driver,
  or the parser. The 2 ms row refresh is independent of the AADL schedule.

## Verification

With a QEMU build that implements TIM2 on the STM32L475, run:

```sh
python3 examples/stm32l475-lab/check-qemu.py /path/to/qemu-system-arm \
  build-lab/example-stm32l475-lab-pok.elf
```

This checks incremental reception, animation entry and progress, retained
image data, and return to serial display on a fresh frame. It does not
check the electrical DM163 interface or establish timing margins.
On the real board, use `one_frame.bin` and `many_frames.bin`, check RGB
and row order, and measure row cadence under sustained serial input
(with and without a connected RTT reader).

[lab]: https://4se03.telecom-paris.fr/tp/print.html
[arm]: ../../doc/meson-arm.md
