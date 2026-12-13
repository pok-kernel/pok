# Cortex-M4: B-L475E-IOT01A in QEMU

Install Meson, Ninja, Python 3 with PyYAML, the Arm GNU bare-metal
toolchain (`arm-none-eabi-gcc` and binutils), and a QEMU with
`qemu-system-arm -machine help` listing `b-l475e-iot01a`.

```sh
meson setup build-arm --cross-file build-aux/cross/b-l475e-iot01a.ini
meson compile -C build-arm
meson test -C build-arm --print-errorlogs
```

The two examples embed their partition images in the kernel ELF:

- `stm32l475-hello-pok.elf` boots POK, prints from a partition through a
  console syscall, and exits.
- `stm32l475-schedule-pok.elf` uses SysTick and POK's cyclic scheduler to
  preempt a runnable partition, run a second one, and resume the first.

Pass `-Dpok_examples=stm32l475-hello` at setup to build just the hello example
(the resulting image is prefixed with `example-`). To run the default hello
image directly:

```sh
qemu-system-arm -M b-l475e-iot01a -nographic -monitor none \
  -semihosting-config enable=on,target=native,userspace=off \
  -kernel build-arm/stm32l475-hello-pok.elf
```

## MPU protection

The image starts in flash at `0x08000000`, uses the board's reset 4 MHz MSI
clock for a 1 ms SysTick, and writes to USART1. Partitions are linked at
their SRAM load addresses: `0x20008000` and `0x20010000` in SRAM1, then
`0x10000000` in SRAM2. Each 32 KiB slot uses two 16 KiB regions:

- **Read/execute:** partition code and constants, not writable.
- **Read/write, execute-never:** data and BSS in the lower 8 KiB, stack in
  the upper 8 KiB.

Partition threads run unprivileged with only their own two regions mapped.
Idle and exception handlers are privileged. SVC and SysTick use the kernel
stack, validate the PSP before saving registers, and install the elected
partition's regions before returning. Without an MPU the kernel fails
closed at boot.

The ARM SVC allowlist exposes bounded console output, tick reads into
aligned writable partition memory, and shutdown only for partitions with
the `shutdown` feature. Other syscall IDs are denied rather than passed to
the generic dispatcher.

## Partition fault recovery

A synchronous fault attributed to an unprivileged partition (MPU access
violation, supported UsageFault, or precise BusFault) discards that
partition's context. The kernel idles for the rest of the faulting slot.
At the start of the partition's next allocated slot, the kernel scrubs its
writable region, reloads the ELF and enters the partition's main thread
with a fresh stack (cold restart). It does not reset peer partitions or
reset the guest clock. A persistent fault can cause at most one restart
attempt per allocated slot. Recovery has not been measured on hardware
and can consume part of that slot.

Kernel/handler faults, failed exception stacking or unstacking, and
imprecise bus faults remain fatal. This target is experimental: single
core, up to two partitions, one soft-float thread each. The MPU enforces
CPU memory accesses; DMA isolation has not been validated. QEMU exit uses
privileged semihosting; leave `userspace=off` and run only images with a
trusted kernel and build.

The QEMU tests cover both examples, five MPU violations, a UsageFault in a
two-partition image, and a single-partition restart. The two-partition
fault tests require the peer to keep running, the faulting partition to
restart in its next slot with restored data and zeroed BSS, and the peer
to retain its state. The scheduling example also checks syscall pointer
rejection and shutdown permissions.

## Verification

The GitHub Actions job **ARM Cortex-M4 B-L475E-IOT01A** cross-builds
and runs the Meson tests on the board model. Run an individual recovery
test locally with:

```sh
meson test -C build-arm --print-errorlogs stm32l475-mpu-peer
```

The same peer-access fixture was also run on a physical B-L475E-IOT01A
using GDB over J-Link/SWD. It showed B faulting while reading A's RAM,
A continuing in its next slot, and only B being reinitialized. B's
startup checks confirmed that its initialized data was restored and its
BSS was zero. This is a hardware smoke test, not a timing or DMA isolation
qualification. If reproducing it on an already programmed board, back up
the affected erase pages first, stop at `pok_shutdown` in the debugger
rather than executing the QEMU semihosting breakpoint, and restore and
verify the original flash afterward.

## From AADL to execution

With Cargo installed in addition to the tools above, run from the repository root:

```sh
cargo build --locked --manifest-path tools/pok-aadl/Cargo.toml
build-aux/spar/test-stm32l475 tools/pok-aadl/target/debug/pok-aadl /tmp/pok-arm-aadl
```

Choose a new output directory. Spar instantiates
[the AADL model](../examples/stm32l475-schedule/model.aadl) and emits
`generated/config.yaml`; Meson uses it to emit the deployment headers and
build `build/stm32l475-aadl-schedule-pok.elf`. The two C payloads are shared
with the handwritten scheduling example. No generated Makefiles are used.
The QEMU test requires A to run, B to start at the model's 12 ms boundary
(rather than the handwritten example's 10 ms), and A to resume and shut down.
CI runs this test in the ARM job.

This backend covers a single CPU and up to two 32 KiB partitions,
with one entry thread per partition. The AADL model supplies the bindings,
memory sizes, schedule, feature flags, and C source names. It does not
generate application code or implement general AADL thread dispatch.

Two partitions may declare one unidirectional event data port connection
with `POK::FIFO_Message_Size` and `POK::FIFO_Depth`. The resulting APEX
queuing ports use FIFO discipline and support only zero-timeout send and
receive. Create and use a port by its local AADL feature name. A receive
buffer must hold the configured maximum message size. The queue lives in
privileged memory, survives partition restarts, and is cleared by module
reset or by the destination using `CLEAR_QUEUING_PORT`. This does not add
APEX process management, partition modes, or blocking waits.

Run the standalone AADL-to-QEMU FIFO regression with:

```sh
build-aux/spar/test-stm32l475-fifo tools/pok-aadl/target/debug/pok-aadl /tmp/pok-arm-fifo
```

## Optional RTT console on hardware

The UART remains the default. To leave USART1 and its pins alone for the
lab's 38,400-baud binary protocol, cross-build with:

```sh
meson setup build-arm-rtt --cross-file build-aux/cross/b-l475e-iot01a.ini \
  -Dstm32l475_console=rtt
meson compile -C build-arm-rtt
```

With the image flashed and the board running, open RTT up-channel 0
(`Terminal`) over SWD. For example, to attach without flashing or
resetting the board:

```sh
probe-rs attach --chip STM32L475VG --protocol swd \
  build-arm-rtt/stm32l475-schedule-pok.elf
```

A J-Link RTT client can also scan kernel SRAM (`0x20000000`–`0x20007fff`)
or use the exact `_SEGGER_RTT` address from `arm-none-eabi-nm` on the
matching kernel ELF. The control block and ring live in kernel BSS,
outside either partition's MPU regions. The RTT wire format is implemented
locally under the POK license; no SEGGER source is included.

There is no input channel. Console calls retain their syscall validation
and report success for valid writes even if some or all output was
dropped. The ring holds up to 1023 bytes; each backend call copies at
most 128 bytes and never waits for a reader. A write that interrupts
another writer is dropped. Interrupt masking is limited to acquiring
the writer flag; the copy does not extend the caller's interrupt mask.
The UART-driven QEMU assertions run only with the UART backend.
As with the UART build, the hello and schedule fixtures use a
semihosting breakpoint to exit; when running on hardware, stop at
`pok_shutdown` if you want to avoid executing it.

## Serial RGB matrix lab

See the [STM32L475 lab example](../examples/stm32l475-lab/README.md) for
the opt-in RTT build, serial protocol and board verification procedure.
