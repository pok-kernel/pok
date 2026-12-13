# PowerPC/PReP hello-world

On Ubuntu 26.04, install `gcc-15-powerpc-linux-gnu`, `meson`, `ninja-build`,
`python3-yaml`, `binutils-powerpc-linux-gnu` and `qemu-system-ppc`. From the repository root:

```sh
meson setup build-ppc --cross-file misc/powerpc-prep.cross
meson compile -C build-ppc
build-aux/test-ppc-prep build-ppc
```

The default cross-build produces a single-core hello-world fixture. The
test boots it on QEMU's 40p machine and checks for `Hello, World!` on the
serial console. The fixture idles after printing; the test runner stops QEMU.

### Run QEMU directly

Do not use the historical `make run` target or pass the ELF to QEMU as
`-kernel`. Convert the ELF to a raw ROM and boot it as firmware:

```sh
powerpc-linux-gnu-objcopy -O binary build-ppc/ppc_hello-pok.elf build-ppc/ppc_hello.rom
qemu-system-ppc -M 40p -bios build-ppc/ppc_hello.rom \
  -display none -monitor none -serial stdio -nic none
```

Look for `POK kernel initialized` followed by `Hello, World!` in the
terminal, not a graphics window. Press Ctrl+C to stop QEMU.

## Ocarina sampling example

With the pinned Ocarina installation on PATH:

```sh
build-aux/ocarina/generate-example data-arrays2 gen-arrays2
meson setup build-arrays2 --cross-file misc/powerpc-prep.cross \
  -Docarina_example=data-arrays2 -Docarina_output="$PWD/gen-arrays2"
meson compile -C build-arrays2
build-aux/test-ppc-prep build-arrays2 ocarina_data_arrays2 'Received value: Bonjour'
```

QEMU checks that the receiver gets the sampled array. The test stops the
emulator because the example keeps running.

## Reproduce the AeroTech09 first-tick stall (#214)

Build the AeroTech09 example as above, replacing `data-arrays2` with
`case-study-aerotech09`, then run
`build-aux/ocarina/test-aerotech09-prep BUILD_DIR`. The test requires the
first four orders in sequence, a received temperature and no fatal errors.

To reproduce the missed first deadline deterministically, temporarily insert
this delay just after `time_last = get_ppc_tb();` in
`pok_bsp_time_init()` in `kernel/arch/ppc/timer.c`, then rebuild:

```c
while (get_ppc_tb() - time_last < 5 * time_inter) {
}
```

This advances the time base by at least five ticks between the initial
time-base read and timer arming, as can happen when the host deschedules
QEMU. The old initialization rejects the expired deadline without arming the
timer: the ROM prints its boot banner but never reaches the receiving
partition in the 10-second test. With unconditional first-tick arming, the same delayed build
passes the unchanged payload checks. Remove the injected delay after testing.
