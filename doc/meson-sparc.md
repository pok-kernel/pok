# SPARC/LEON3 hello-world

On Ubuntu 26.04 install `gcc-15-sparc64-linux-gnu`, `meson`, `ninja-build`,
`python3-yaml` and `qemu-system-sparc`. From the repository root:

```sh
meson setup build-sparc --cross-file misc/sparc-leon3.cross
meson compile -C build-sparc
build-aux/test-sparc-leon3 build-sparc
```

The cross build produces a big-endian SPARC V8 ELF. The smoke test boots it
on QEMU's `leon3_generic` machine and checks the partition's serial output.
The guest idles after printing; the runner stops QEMU.
