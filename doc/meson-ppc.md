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
