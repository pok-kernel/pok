# PowerPC/PReP hello-world

On Ubuntu 26.04, install `gcc-15-powerpc-linux-gnu`, `meson`, `ninja-build`,
`python3-yaml` and `qemu-system-ppc`. From the repository root:

```sh
meson setup build-ppc --cross-file misc/powerpc-prep.cross
meson compile -C build-ppc
build-aux/test-ppc-prep build-ppc
```

This cross-build supports the single-core hello-world fixture only. The test
boots a ROM on QEMU's 40p machine and checks the partition's serial output.
The fixture idles after printing; the test runner stops QEMU.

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
