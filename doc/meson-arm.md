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
their SRAM1 load addresses (`0x20008000` and `0x20010000`). Each 32 KiB slot
uses two 16 KiB regions:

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

The QEMU tests run both examples and five variants of the scheduling image
that exercise peer memory, kernel RAM, MMIO, write protection of code, and
execute-never RAM. The scheduling example also checks syscall pointer
rejection and shutdown permissions. The fault variants require a MemManage
diagnostic and a nonzero exit; a hang or a generic crash does not pass.

This target remains experimental: single core, up to two partitions, one
soft-float thread each. The MPU enforces CPU memory accesses; it does not
provide availability isolation. A partition fault stops the whole image.
There is no restart or recovery policy, and physical hardware and DMA
isolation have not been validated. QEMU exit uses privileged semihosting;
leave `userspace=off` and run only images with a trusted kernel and build.
