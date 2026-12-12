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

The original events, mutexes, timed mutexes and semaphores demos can also be built without
Make. These are separate from the automated tests and keep running until
you stop QEMU:

```sh
meson setup build-examples -Dpok_tests= -Dpok_examples=events,mutexes,mutexes-timed,semaphores
meson compile -C build-examples
qemu-system-i386 -display none -monitor none -serial stdio -nic none \
    -kernel build-examples/example-events-pok.elf
```

To test the original events demo's delivery path with three notifications
and clean guest shutdown (without changing the interactive image):

```sh
meson setup build-events -Dpok_tests=standalone_events
meson test -C build-events --print-errorlogs
```

The standalone semaphore test verifies that the waiting thread completes
each of its two waits after the corresponding signal, then shuts down QEMU.
It uses a shorter sender delay to exercise both waits in the first partition
slot; the interactive image retains its original timing.

```sh
meson setup build-semaphores -Dpok_tests=standalone_semaphores
meson test -C build-semaphores --print-errorlogs
```

The untimed mutex test verifies that a contender blocks while the owner
holds the mutex, then acquires it and reads the protected value after
handoff. The interactive image continues to loop; the test shuts down.

```sh
meson setup build-mutex -Dpok_tests=standalone_mutexes -Dpok_examples=mutexes
meson test -C build-mutex --print-errorlogs
meson compile -C build-mutex example-mutexes-pok.elf
```

The timed mutex test holds a mutex across a contender's 5 ms timed lock
attempt. It checks the timeout status and elapsed guest time (5–20 ms),
then verifies that a retry acquires the mutex and reads the owner's value
after release. Only the test image shuts down automatically.

```sh
meson setup build-timed-mutex -Dpok_tests=standalone_mutexes_timed
meson test -C build-timed-mutex --print-errorlogs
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

## Coverage and profiling migration inventory

The following workflows produce different artifacts and are not interchangeable:

| Legacy entry point | Make-independent workflow | Remaining limitation |
| --- | --- | --- |
| `make configure-xcov`, then an example's `make run`, or `make -C examples coverage-all`. The floppy rules prepare the ELF, collect a Couverture trace and use XCOV to generate kernel and relocated-partition HTML. | [Hello-world instruction coverage](#hello-world-instruction-coverage) produces CSV and standalone HTML for both components. CI checks that both have observed instructions and that the HTML totals match the CSV. | Only one x86 fixture is verified. The all-examples sweep, Couverture binary trace and native XCOV reports are unverified; they require a compatible emulator and XCOV. |
| `misc/conf-env.pl --with-spoq x86` and an example's `make run` use `qemu-spoqed -spoq` and capture `spoq.output`. The alternate `make spoq QEMU-SPOQ=…` target passes `--sys-profile`. Both use `misc/spoq.conf`. | [Syscall and interrupt counts](#hello-world-syscall-entry-counts) provide CSV counts for the x86 fixture. [Kernel execution profiling](#kernel-execution-profile) separately counts translation-block entries; it is not a timing profile. | No compatible SPOQ build was verified. The CSVs do not replace the duration histograms, live visualization or segment tracking. |
| Cheddar instrumentation extracts scheduling events and architecture information from guest serial records. | [Cheddar scheduling traces](#cheddar-scheduling-traces) export two XML files from the Meson events fixture. | The XML describes scheduling and architecture, not coverage or interrupt duration. |

This inventory does not retire any example or remove a legacy entry point.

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

## Hello-world syscall entry counts

Stock QEMU's x86 TCG interrupt log can count calls to the POK syscall gate
without Make or a modified emulator (tested on QEMU 11.1.2):

```sh
meson setup build-syscalls -Dpok_tests=hello_world_shutdown_qemu
meson test -C build-syscalls --print-errorlogs
python3 build-aux/syscall-counts-x86.py build-syscalls build-syscalls/syscalls.csv
```

The exporter counts software interrupt 42 (hex 2a) from ring 3, using the
guest's EAX register as the numeric syscall ID. The fixture produces one
console write (10) and one shutdown (707). These are **entry** counts, not
successful returns. QEMU's diagnostic log format is not a stable API; the
exporter rejects a log missing either expected call instead of returning an
empty report.

To also count x86 hardware interrupt deliveries from the same boot:

```sh
python3 build-aux/syscall-counts-x86.py --hardware-report build-syscalls/hardware.csv \
  build-syscalls build-syscalls/syscalls.csv
```

The optional CSV groups QEMU's hardware delivery records by decimal interrupt
vector, not by IRQ line. It covers the whole boot (including firmware) and
excludes CPU exceptions and software interrupts. The exporter requires at
least one POK timer delivery (vector 32, hex 20); the exact count varies with
timing. Delivery does not imply handler completion.

These are fixture-scoped counts only. The legacy SPOQ configuration in
`misc/spoq.conf` also requested duration histograms and segment tracking;
neither is measured here. The original workflow needs a compatible
`qemu-spoqed` build: stock QEMU rejects the legacy `-spoq` and
`--sys-profile` options. No compatible source release or binary was verified.
See the [POK validation training slides](https://pok-kernel.github.io/assets/04-pok-training-validation-certification.pdf#page=24)
for the original tool's role.

## Hello-world instruction coverage

For the single-partition x86 hello-world fixture, stock QEMU can produce an
instruction-address coverage CSV and an optional standalone HTML report
without Make, an emulator patch, or XCOV.
In addition to the Meson build dependencies, use GNU binutils and coreutils
and QEMU with the TCG `one-insn-per-tb` accelerator option (tested on 11.1.2):

```sh
meson setup build-coverage -Dpok_tests=hello_world_shutdown_qemu -Dc_args=-DPOK_NEEDS_COVERAGE_INFOS
meson test -C build-coverage --print-errorlogs
python3 build-aux/coverage-x86.py build-coverage build-coverage/coverage.csv \
  --html build-coverage/coverage.html
```

The first boot reads the partition's x86 code-segment base from the guest's
existing relocation diagnostic. The second boot logs single-instruction TCG
block entries with chaining disabled. The exporter checks both boots for the
hello-world output and an unchanged load address. Each CSV row is an
instruction address decoded by GNU objdump in the kernel or partition
`.text` section. `observed=1` means QEMU dispatched the instruction during
the traced boot, not necessarily that the instruction retired. The report
gives both ELF-linked and guest-linear addresses so the partition's
relocation is explicit. It excludes other sections (including kernel
`.text.realmode`), and does not report source, branch, or timing coverage. Timer-dependent kernel
paths can differ between runs. The optional HTML uses the exact same rows
from that run, with separate kernel and partition tables and observed/total
counts for each.

The legacy Couverture workflow still needs a compatible QEMU that writes
the Couverture binary trace and an `xcov` supporting the legacy commands
in `misc/mk/grub-floppy.mk`. On stock QEMU 11.1.2 the old
`-trace pok.elf.trace` argument is interpreted as an event name, not a
trace output filename; the binary trace and the XCOV HTML reports cannot
be reproduced with that setup. The CSV and HTML are fixture-scoped alternatives,
not a reader or writer of Couverture traces. Cheddar scheduling trace export
is a separate workflow.
