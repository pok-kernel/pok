# Cortex-M4: B-L475E-IOT01A in QEMU

Install Meson, Ninja, Python 3 with PyYAML, the Arm GNU bare-metal
toolchain (`arm-none-eabi-gcc` and binutils), and a QEMU with
`qemu-system-arm -machine help` listing `b-l475e-iot01a`.

```sh
meson setup build-arm --cross-file build-aux/cross/b-l475e-iot01a.ini
meson compile -C build-arm
meson test -C build-arm --print-errorlogs
```

The build produces two kernel ELFs with embedded partition images:

- `stm32l475-hello-pok.elf` boots POK, prints from a partition through a
  console syscall, and exits.
- `stm32l475-schedule-pok.elf` uses SysTick and POK's cyclic scheduler to
  preempt a runnable partition, run a second one, and resume the first.

Pass `-Dpok_examples=stm32l475-hello` at setup to build just the hello example
(the resulting image is prefixed with `example-`). To run the default hello
image directly:

```sh
qemu-system-arm -M b-l475e-iot01a -nographic -monitor none \
  -semihosting-config enable=on,target=native \
  -kernel build-arm/stm32l475-hello-pok.elf
```

The image starts in flash at `0x08000000`, uses the board's reset 4 MHz MSI
clock for a 1 ms SysTick, and writes to USART1. Each partition is linked
at its SRAM1 load address: `0x20008000` and `0x20010000`. The top 8 KiB of
each 32 KiB slot is its thread stack. SVC and SysTick run on the kernel stack;
exception return restores the selected thread's PSP context.

This is an experimental **trusted-code** target. Thread mode remains
privileged and there is no MPU enforcement: these examples demonstrate
time partitioning, **not memory or privilege isolation**. This configuration
supports one core, one thread per partition, up to two partitions, and
soft-float code. Generated deployments, health-monitor recovery, and
physical board operation are not validated. Shutdown in these examples
requires QEMU semihosting; run only images you trust.
