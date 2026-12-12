# Ocarina smoke tests (x86/QEMU)

Install the pinned Ocarina with `build-aux/ocarina/install` and add its
`bin` directory to PATH. With the normal Meson/QEMU dependencies installed:

Run the same suite as CI from the repository root:

```sh
build-aux/ocarina/test-examples "$PWD/ocarina-tests"
```

The output directory must be new. Pass example names after the directory to
run only those examples. The suite covers array delivery and CPU defaults,
partition/thread startup and allocation, exception recovery, buffer and
blackboard payload delivery, event delivery, and inter-partition queuing and sampling. Each test has its own build
directory; no generated Makefiles are invoked.

## Schedule preflight for legacy model probes

`python3 build-aux/ocarina/check-schedule.py path/to/kernel/deployment.h`
checks the pinned Ocarina backend's decimal deployment macros without
changing the header or running Make. It verifies slot counts, durations,
allocation IDs and the major-frame sum. Pass `--require-partition ID` for
each partition the model requires to run; an unused partition is not
automatically an error. This opt-in check does not verify the order or
intended duration of windows, intra-partition policies or application
behavior. See the FCC, Integrated and SIGAda09 example READMEs for
case-specific commands and expected outcomes.

## Data arrays, step by step

```sh
build-aux/ocarina/generate-data-arrays "$PWD/ocarina-data-arrays"
meson setup build-ocarina -Dpok_tests= -Docarina_output="$PWD/ocarina-data-arrays"
meson test -C build-ocarina --print-errorlogs ocarina_data_arrays
```

Use a new output directory when regenerating. Meson builds both partitions
and the kernel without invoking the generated Makefiles. The adapter assumes
the model's generated partition order (receiver, then sender) and converts
legacy millisecond schedule and partition timing values to nanoseconds.
The test requires three successive messages and a clean QEMU shutdown.
The legacy POK Make build is no longer run in CI.

## PowerPC partition scheduling

```sh
build-aux/ocarina/test-partitions-scheduling-prep "$PWD/ocarina-scheduling-prep"
```

This uses the original `partitions-scheduling` PowerPC/PReP model. It checks
the generated static schedule (two 2 s slots in a 4 s major frame), then verifies
two major frames in QEMU 40p using timestamps from the guest clock. The 100 ms
task dispatches first under RMS in partition 1; the 300 ms task dispatches first
under RR in partition 2. Both tasks must run periodically in each of their
partition's slots. The example runs indefinitely; the runner stops QEMU and
retains the serial log. This is separate from the `partitions-threads` fixture.

## Partition and thread startup

```sh
build-aux/ocarina/generate-example partitions-threads "$PWD/ocarina-threads"
meson setup build-ocarina-threads -Dpok_tests= -Docarina_example=partitions-threads -Docarina_output="$PWD/ocarina-threads"
meson test -C build-ocarina-threads --print-errorlogs ocarina_partitions_threads
```

The smoke test checks the generated thread-start callback, execution in
both partitions, and allocation, writes and frees in the second partition.

### ARINC 653 threads (C model)

```sh
build-aux/ocarina/test-examples "$PWD/ocarina-arinc-threads" arinc653-threads
```

The x86/QEMU test checks that partition 1's initialization callback runs
once, before the first of two alternating periodic activations of each
partition, then requires a clean shutdown. Generation adapts a copy of
the original model to Ocarina 2021.1, preserving its 500 ms partition slots
and 1 s major frame. The old health-monitor and memory-access annotations
are not exercised, and the separate `sample-ada` variant is unchanged.

## Exception recovery

```sh
build-aux/ocarina/generate-example exceptions-handled "$PWD/ocarina-exceptions"
meson setup build-ocarina-exceptions -Dpok_tests= -Docarina_example=exceptions-handled -Docarina_output="$PWD/ocarina-exceptions"
meson test -C build-ocarina-exceptions --print-errorlogs ocarina_exceptions_handled
```

The test triggers an x86 divide exception on message 2. It requires the
generated handler to restart the receiver partition and the restarted
receiver to process message 3. Empty queue polls are skipped rather than
dispatching the receiver callback with an uninitialized value.

## Timed inter-partition queueing

```sh
build-aux/ocarina/test-examples "$PWD/ocarina-timed-queue" middleware-queueing-timed
```

The receive partition runs first. The smoke test checks that its first
receive from an empty queue returns a timeout and no bytes, 4–8 ms after
the call in guest time (a 4 ms model deadline plus scheduler tolerance).
It then checks delivery of 0, 1, and 2 in order and clean QEMU shutdown.
This does not test a sender timeout on a full queue.

## Middleware blackboard

```sh
build-aux/ocarina/test-examples "$PWD/ocarina-blackboard" middleware-blackboard
```

The generated single-partition model must deliver 256, allow a second read
of 256 without another display, then deliver 257 and 258 before QEMU
shuts down. The payloads also check that the callbacks use the model's
integer width. This does not cover the separate `local_impl` demo.

## Middleware sampling

```sh
build-aux/ocarina/test-examples "$PWD/ocarina-sampling" middleware-sampling
```

The smoke test checks delivery of value 3 and clean shutdown, not sample
expiry or replacement.

## Integrated case studies (#164)

Run the retained single-node smoke tests:

```sh
build-aux/ocarina/test-examples "$PWD/ocarina-case-studies" \
  case-study-aerotech09 case-study-ardupilot case-study-osadl11
```

These replace the corresponding legacy x86 compile checks with generation,
a Meson build, and an exact payload assertion followed by QEMU shutdown.
AeroTech09 checks a fresh sampling-port value (`42`); the smoke sender
uses a fixed value because a sampling port may overwrite earlier writes.
ArduPilot checks that flight management receives the simulated GPS fix,
that throttle receives speed `45`, and that yaw receives a valid sample.
This exercises sampling-port delivery, not flight-control correctness.
OSADL11 checks that the receiver gets the first queued value (`1`).
The receiver logs and skips inputs for which the quotient is undefined,
then continues with the next input. A separate hosted regression exercises
this path. Neither test verifies the legacy health-monitor recovery policy.

To reproduce the PowerPC/PReP compile checks, use the same generated
directories (or generate each with `generate-example`):

```sh
for study in aerotech09 osadl11; do
  meson setup "build-ppc-$study" --cross-file misc/powerpc-prep.cross \
    -Docarina_example="case-study-$study" \
    -Docarina_output="$PWD/ocarina-case-studies/case-study-$study"
  meson compile -C "build-ppc-$study" "ocarina_case_study_$study-pok.elf"
done
```

### Verification and remaining work

Generator: pinned Ocarina 2021.1 from `build-aux/ocarina/install`.
x86: GCC 13.3.0, Meson 1.3.2 and QEMU 8.2.2. Cross-build probes:
GCC 15.2.0 and Meson 1.10.1. The source set for each probe was taken
from its pre-removal build inputs, plus POK's AADL library and the pinned
`arinc653.aadl` property set. See the [baseline inventory][baseline].

| Case and architecture | Generator and build result | Runtime and disposition |
| --- | --- | --- |
| AeroTech09, x86/QEMU | Ocarina + Meson pass after mapping the legacy slot properties and setting a nonzero sampling refresh period. | Verified replacement: fresh temperature payload and clean shutdown. |
| AeroTech09, PowerPC/PReP | Ocarina + Meson pass. | The 40p smoke test checks temperature delivery and the first four orders in sequence, without guest assertions. Both order queues hold eight messages to buffer periodic releases between major-frame flushes; the runner stops QEMU at its timeout. |
| AeroTech09, SPARC/LEON3 | Ocarina + Meson pass after the LEON3 fixes. | QEMU checks representative sampling payload delivery. |
| ArduPilot, x86/QEMU | Ocarina + Meson pass for all four partitions. Receive ports have a nonzero refresh period, and callbacks skip empty, stale or incorrectly sized samples. | Verified replacement: GPS fix, throttle payload, yaw sample, and clean shutdown. |
| [FCC](../../examples/case-study-fcc/README.md), two x86 nodes | Ocarina generates both nodes after aligning the inceptor position type with the AISLC input. | Both nodes are archived as model references. Pilot has no application threads and schedules 3500 ms of slots in a 1000 ms frame; position does not schedule its network partition. No application payload contract was recovered or verified in QEMU. |
| [Integrated](../../examples/case-study-integrated/README.md), x86 and PowerPC/PReP | Stock Ocarina rejects legacy properties on both targets. With declaration-only additions, ARINC653 generation succeeds, but the schedule preflight rejects 120 ms of slots in a 100 ms frame. | Both variants are archived as model references, with no supported build or boot. Warm restart and memory permissions remain unverified. |
| MILS, two x86 nodes | Ocarina + Meson build both nodes, retaining all partitions and their original windows. | Verified delivery of distinct integers on all three lanes in QEMU; no isolation claim. |
| OSADL11, single-node x86/QEMU | Ocarina + Meson pass after supplying `Compute_Execution_Time` instead of `Recover_Execution_Time`. | Verified replacement: first queued payload and clean shutdown. The separate distributed model is outside this check. |
| OSADL11, single-node PowerPC/PReP | Ocarina + Meson pass. | The 40p smoke test asserts `Received value 1` and stops QEMU at the configured timeout. It does not assert error recovery. |
| OSADL11, single-node SPARC/LEON3 | Ocarina + Meson pass after the LEON3 fixes. | QEMU checks representative queued payload delivery. |
| [SIGAda09](../../examples/case-study-sigada09/README.md) | Make-free builds preserve the FIFO policies and 200/200/100 ms windows. QEMU on x86 and PowerPC/PReP verifies ceiling boost/restoration and ordered buffer delivery. | Both variants retained. The legacy read-only annotation remains model metadata; enforcement is outside the supported demo. |

The disposition above retires the two Integrated build variants and the two-node FCC build.

[baseline]: https://github.com/pok-kernel/pok/issues/120#issuecomment-7520141045

### Distributed RTL8029 examples

Use the same Ocarina 2021.1 toolchain as the other generated examples, an
x86 compiler and binutils with 32-bit ELF support, Meson, Ninja, Python with
PyYAML, and QEMU with the `ne2k_pci` device and Unix `stream` backend.

From the repository root, set `example` to `network`,
`case-study-osadl11-distributed`, or `case-study-mils` and run:

```sh
out=$(mktemp -d)
build-aux/ocarina/generate-example "$example" "$out/gen"
for node in sender receiver; do
  meson setup "$out/$node" -Dpok_tests=[] -Docarina_example="$example" \
    -Docarina_node="$node" -Docarina_output="$out/gen"
  meson compile -C "$out/$node"
done
python3 build-aux/ocarina/test-distributed.py "$(command -v qemu-system-i386)" \
  "$out/sender/"*pok.elf "$out/receiver/"*pok.elf "$example"
```

The test boots both guest kernels, connects them over a private Unix socket,
and checks that a nonzero integer logged by the sender arrives in the receiving
application. For MILS, the sender's test builds use distinct probes and the
receiver must report 202 (TOPSECRET), 101 (SECRET), and 303 (UNCLASSIFIED).
The test retains the legacy Blowfish, DES, and Caesar callbacks; it does not
test confidentiality, partition isolation, or fault recovery. The periodic
driver thread polls once per release rather than entering the legacy
non-returning polling loop. No TAP device, root privileges, host IP configuration, or POK
Makefiles are used. The runtime uses the existing broadcast fallback on this
isolated link. This is a delivery check, not a verification of traffic isolation
or the legacy case study's fault-recovery scenarios. The standalone
`case-study-osadl11` topology is outside this workflow.

## Heterogeneous and legacy language examples

From the repository root, with the pinned Ocarina 2021.1, the standard x86
Meson/Ninja dependencies and QEMU on PATH:

```sh
build-aux/ocarina/test-examples "$PWD/legacy-language-tests" \
  heterogeneous-partitions heterogeneous-partitions-second esterel lustre-academic simulink
```

All deployments below use i386 partition ELFs and run under QEMU. The smoke
tests use the original callbacks and model schedule, and explicitly shut
down after the expected amount of work.

| Example | Retained inputs and observed behavior | Toolchain limits |
| --- | --- | --- |
| `heterogeneous-partitions` | `intel` deployment, partitions `part21` and `part22`; both tasks in each partition run under the modeled RMS/RR schedulers. | The model binds both processor instances to `x86_qemu`; this is not a PowerPC boot. |
| `heterogeneous-partitions-second` | The same model's `powerpc`-named deployment, partitions `part11` and `part12`; both tasks in each partition run. | Despite its instance name it also declares x86. No inter-processor connection is modeled. |
| `esterel` | Compile the checked-in `esterel-code/test2.c`; producer → divider → printer delivers 4, 4, 4 from input 8. | The file identifies eicfastc v7_51i24; no Esterel source is retained here, so source regeneration is not verified. |
| `lustre-academic` | Compile the checked-in `lustre-code/inc.c`; producer → accumulator → printer delivers 0, 2, 4 from input 2. | The maintained Verimag Lustre V4 distribution can regenerate compatible C for this fixture (see below). The original ec2c 0.5 output has not been reproduced. The standalone host loop and checked-in binary are not build inputs. |
| `simulink` | Compile the model's three checked-in C callbacks; the receiving partition prints pairs (10, 20), (11, 21), (12, 22). | This verifies the C integration, not Simulink code generation: the tree has no Simulink model or generated Simulink component for this example. |
| `ada-runtime` | Compile the retained Ada callback and GNAT's `Interfaces.C` runtime unit as i386 objects. The smoke wrapper requires an Ada probe to return the runtime's scalar conversion of a newline before it runs the unchanged callback and prints `beep`. | This links only the freestanding runtime code used here, not a full Ada runtime. |

The Esterel and Simulink regeneration inputs are also absent from the
repository's initial import. The Esterel AADL model names the compiled
`test2.o`, and the Simulink AADL model names C callbacks. Regeneration would
first require locating the original Esterel source and the actual Simulink
model (if one was used for this deployment); reconstructing them from the C
would not verify the historical generator paths.

To check Lustre regeneration, use a disposable source worktree and put
the [Verimag Lustre V4 Linux x86-64 distribution](https://www-verimag.imag.fr/DIST-TOOLS/SYNCHRONE/lustre-v4/distrib/index.html)
on `PATH` together with the pinned Ocarina. Versions verified: Linux64
`XX-v1.0.10` (Pollux 2.52, ec2c 0.68). Its Ubuntu-built binaries require a
compatible glibc runtime. From the disposable worktree root:

```sh
(
  set -eu
  work=$(mktemp -d)
  sources=$PWD/examples/lustre-academic/lustre-code
  cp "$sources/test.lus" "$work/"
  cd "$work"
  lus2ec test.lus inc
  ec2c inc.ec
  # Use freestanding POK libc headers instead of host headers.
  sed -e 's@^#include <stdlib.h>@#include <libc/stdlib.h>@' \
      -e 's@^#include <string.h>@#include <libc/string.h>@' inc.c > "$sources/inc.c"
  cp inc.h "$sources/inc.h"
)
build-aux/ocarina/test-examples "$PWD/lustre-regeneration-test" lustre-academic
```

The generated expanded code matches the retained `inc.ec` apart from the
final period after `tel`. The current compiler emits different C from ec2c
0.5; the test verifies the same cross-partition output (0, 2, 4), not
byte-identical regeneration or equivalence for all input sequences. The
default Meson test still builds the checked-in C and does not need Lustre.

Ada is opt-in so the default C-only suite does not require GNAT. On Ubuntu 26.04, install `gnat-15-i686-linux-gnu` for the i386 target:

```sh
build-aux/ocarina/test-examples "$PWD/ada-runtime-test" ada-runtime
```

The GNAT installation must supply its matching `Interfaces.C` sources.
Meson compiles them in the build tree and the partition linker discards
unused sections; it does not link the hosted Linux `libgnat`. These Ada units
need no binder or runtime initialization. Ada elaboration, tasking, and
exception support are not verified. The disputed Ada APEX bindings are
not used; their provenance remains tracked separately in
[#30](https://github.com/pok-kernel/pok/issues/30).

For Esterel and Lustre, the generator adapter fixes output-parameter
assignment in the pinned backend's wrappers. For the three queueing models
it also prevents empty polls from reaching callbacks with uninitialized
data. Generated sources and intermediate objects stay in the output tree;
neither the legacy POK Makefiles nor Ocarina's generated Makefiles are used.

### Reproducing the AeroTech09 PReP timeout

After building the PReP AeroTech09 image in Meson, run the same payload
check as CI:

```sh
build-aux/ocarina/test-aerotech09-prep build-aerotech09
```

For concurrent trials, give each invocation its own directory containing
a copy or link to `ocarina_case_study_aerotech09-pok.elf`; the runner writes
a ROM and serial log alongside it. Save the command output separately for
each run to retain the host scheduling and guest register diagnostics on
timeout. Compare clean builds before and after a candidate fix under the
same CPU limits. Keep the 10-second cutoff and payload assertions intact.
