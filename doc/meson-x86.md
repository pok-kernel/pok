# Building and testing x86 images with Meson/Ninja

On Ubuntu 24.04 (x86-64 host):

```sh
sudo apt-get install build-essential meson ninja-build python3-yaml qemu-system-x86
meson setup build
meson test -C build --print-errorlogs
```

This builds and boots all nine single-processor x86 tests. You can select
a subset with `-Dpok_tests=hello_world_shutdown_qemu,events` at setup. The
source tree can be read-only: generated headers, per-partition libpok archives, kernel objects,
and test images are all under the selected build directory. Use a separate
directory for each build configuration.

The YAML deployment files determine the ordered partition list and each
partition's configuration. Meson generates only headers, not Makefiles:
the kernel and all partitions compile against their own headers. Ninja
tracks the linker scripts, partition ELFs, and the archive generated from
them. The packer applies the legacy padding to the archive copy, not to the
partition ELF files.

## Standalone examples

The original events, mutexes and semaphores demos can also be built without
Make. These are separate from the automated tests and keep running until
you stop QEMU:

```sh
meson setup build-examples -Dpok_tests= -Dpok_examples=events,mutexes,semaphores
meson compile -C build-examples
qemu-system-i386 -display none -monitor none -serial stdio -nic none \
    -kernel build-examples/example-events-pok.elf
```

## Legacy Make build

Other targets and workflows (including AADL/XML-generated applications,
SMP tests and examples not ported to Meson) still use Make. For the original
x86 hello-world smoke test, install the legacy dependencies on Ubuntu 24.04:

```sh
sudo apt-get install -y build-essential mtools perl libxml-libxml-perl \
    libxml-simple-perl libfile-copy-recursive-perl bc qemu-system-x86
./misc/smoke-x86
```

For the legacy Avocado suite, configure with `make configure`, install
`misc/requirements.txt` into a Python virtual environment with its `bin/`
on `PATH`, then run `make -C testsuite/unitary_tests check`.

## Cheddar scheduling traces

Use a separate instrumented build directory; tracing changes serial output.
For the events fixture:

```sh
meson setup build-trace -Dpok_tests=events -Dcheddar_trace=true
meson compile -C build-trace
qemu-system-i386 -display none -monitor none -serial stdio -no-reboot \
  -kernel build-trace/events-pok.elf >build-trace/serial.log
python3 build-aux/cheddar-trace.py build-trace/serial.log build-trace
```

This writes `cheddar-events.xml` and `cheddar-archi.xml` without invoking Make.

## Kernel execution profile

With stock QEMU, GNU readelf and coreutils installed:

```sh
meson setup build-profile -Dpok_tests=hello_world_shutdown_qemu
meson compile -C build-profile
python3 build-aux/profile-x86.py build-profile/hello_world_shutdown_qemu-pok.elf build-profile/profile.csv
```

The CSV counts translation-block entries within the kernel ELF's text range.
These are execution counts, not time measurements, instruction coverage or
partition coverage. This does not read or replace the legacy XCOV trace format
or reproduce SPOQ reports.
