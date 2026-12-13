# STM32L475 LED matrix lab in Ada

The serial parser, display consumer, screensaver and privileged USART1/TIM2/DM163
driver are written in Ada. The separate [C example](../stm32l475-lab/README.md)
is unchanged. Both use the same POK kernel and APEX library.

The three application partitions use only APEX for time and communication.
The [AADL model](model.aadl) shows the USART1 and DM163 device connections
alongside the inter-partition ports and 5/4/1 ms schedule. In this deployment:

- The USART1 interrupt appends to the receive ring. A nonblocking APEX receive
  drains up to 32 ordered 16-bit events; overflow yields an error marker and
  returns the parser to frame-marker search.
- The display sends ordered pixel batches over an APEX FIFO endpoint. POK
  validates the entire batch before feeding the framebuffer sink. The device
  endpoint writes to the back buffer; the ordinary inter-partition update
  FIFO still has depth 32. Only a complete back buffer is swapped in, at
  row 0. While it waits, writes return `NOT_AVAILABLE` and UART bytes
  accumulate in the receive ring.
- A one-byte APEX sampling write publishes display mode and phase. TIM2
  latches them at the start of a scan and refreshes independently of partition
  scheduling. The driver holds the last mode until the application updates it.
- Device endpoints support creation, ID lookup and the applicable
  nonblocking send, receive or sampling write. They do not expose queue
  clear or port status. The Ada deployment does not expose the original
  lab-specific application syscalls.

From the repository root, using fresh output directories:

```sh
cargo build --locked --manifest-path tools/pok-aadl/Cargo.toml
tools/pok-aadl/target/debug/pok-aadl --stm32l475 stm32_lab::lab.arm \
  "$PWD/lab-ada-generated" examples/stm32l475-lab-ada/model.aadl \
  examples/stm32l475-schedule/pok-properties.aadl
meson setup build-lab-ada --cross-file build-aux/cross/b-l475e-iot01a.ini \
  -Dstm32l475_console=rtt -Dpok_examples=stm32l475-lab-ada \
  -Dspar_example=stm32l475-lab-ada -Dspar_output="$PWD/lab-ada-generated" \
  -Dstm32_ada_compiler=/path/to/arm-eabi-gcc
meson compile -C build-lab-ada
```

The board image is `build-lab-ada/example-stm32l475-lab-ada-pok.elf`.

If GNAT does
not have a default runtime, use a compiler wrapper that passes
`--RTS=/path/to/light-cortex-m4-runtime`. The GCC runtime directory must
expose `adainclude` and `adalib` (for GNAT FSF's light-cortex-m4
distribution, point them at `gnat` and `adalib` respectively).

The compiler must generate Cortex-M4 Thumb code with the soft-float ABI.
POK owns startup and links the Ada object without the binder or a board
runtime. The screensaver exports `main`, uses APEX sampling and `GET_TIME`,
and provides a local last-chance handler for failed Ada checks.


## Verify

Use the original lab's wire format and the J-Link virtual serial port at
38400 baud. On a suitable emulator, run the shared checker:

```sh
python3 examples/stm32l475-lab/check-qemu.py /path/to/qemu-system-arm \
  build-lab-ada/example-stm32l475-lab-ada-pok.elf
```

QEMU needs the STM32L475 TIM2, FLASH latency and clock models. Check
electrical RGB output and scan timing on the real shield.
