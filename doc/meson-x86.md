# Meson/Ninja x86 prototype

On Ubuntu 24.04 (x86-64 host):

```sh
sudo apt-get install build-essential meson ninja-build python3-yaml qemu-system-x86
meson setup build
meson test -C build --print-errorlogs
```

This prototype builds and boots the hello-world and three-partition events
test images. It does not replace the Make build. The source tree can be
read-only: generated headers, per-partition libpok archives, kernel objects,
and test images are all under the selected build directory. Use a separate
directory for each build configuration.

The YAML deployment files determine the ordered partition list and each
partition's configuration. Meson generates only headers, not Makefiles:
the kernel and all partitions compile against their own headers. Ninja
tracks the linker scripts, partition ELFs, and the archive generated from
them. The packer applies the legacy padding to the archive copy, not to the
partition ELF files.
