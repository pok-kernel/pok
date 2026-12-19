# ARINC 653 Part 1-5 baseline

The [service matrix](../testsuite/arinc653/part1-5.json) inventories Part 1-5
§3 service entry points against the recorded POK source revision. It covers
x86/QEMU, PowerPC/PReP, SPARC/LEON3, STM32L475, Pico 2 Cortex-M33 and Pico 2
Hazard3. It is not a conformance claim or a list of symbols enabled in every
deployment. C wrappers depend on deployment feature macros. Ada binding
availability does not establish runtime behavior.

Each service has a source-level default and optional target overrides:
`absent` means no C entry point for that target, `stub` means an entry point
that returns without doing the requested work, `known-gap` records a concrete
discrepancy, and `unverified` means implementation evidence only. A fixture
records the behavior tested, not a pass for the entire service. Fixture
evidence in the matrix applies only to single-core x86/QEMU. Native IPC
fixtures verify backend behavior, not APEX return codes or OUT parameters.
This inventory is distinct from the cross-target evidence below. No
multicore profile is claimed.

The initial parity baseline is the configured sampling exchange and
numeric-error status cases through C APEX, plus the five named native IPC
backend fixtures. Extend those cases before treating another port as on par;
the existing cases alone are not the Phase 1 exit criteria.

## Cross-target coverage in CI

These are selected, checked behaviors, not a declaration of full service
parity. The [CI workflow](../.github/workflows/tests.yml) is the source of
truth for which deployments and fixtures run.

| Target | Current coverage beyond boot | What this does not establish |
| --- | --- | --- |
| x86/QEMU | Reference single-core timing, lifecycle, IPC, and health-monitoring fixtures. | The same behavior on other ports. |
| PowerPC/PReP | Shared APEX FIFO and round-robin timing, partition status/mode, process lifecycle, sampling, and event, semaphore, blackboard and buffer lifecycle. Public warm recovery after an application error; native priority-ceiling mutex fixture; generated SIGAda09 process and buffer checks. | Framed queuing and native numeric-error recovery. |
| SPARC/LEON3 | Shared APEX FIFO and round-robin timing, partition status/mode, process lifecycle, sampling, and event, semaphore, blackboard and buffer lifecycle. Public warm recovery after an application error. | Framed queuing, native numeric-error recovery, and the priority-ceiling mutex fixture. |
| STM32L475 | Cortex-M scheduling and fault probes; public APEX clock and read-only partition status in the schedule fixture; generated sampling and FIFO examples. | The ARM sampling/FIFO implementation is distinct; these checks do not verify generic blocking IPC or the full public timing and lifecycle fixtures. |
| Pico 2 Cortex-M33 | UF2 build, scheduling/MPU recovery on the Cortex-M33 QEMU test platform, public APEX clock and read-only partition status, and shared small-port APEX sampling. | Full public timing and process lifecycle, generic blocking IPC, or RP2350 silicon behavior. |
| Pico 2 Hazard3 | UF2 build, scheduling/PMP on QEMU RV32 virt, public APEX clock and read-only partition status, and shared small-port APEX sampling. | Full public timing and process lifecycle, generic blocking IPC, or Hazard3-specific PMP, timer and recovery on hardware. |

The six targets use the same public APEX clock assertion in their timing or
schedule fixtures. On the three small ports, read-only partition status does
not establish support for changing partition mode.

STM32, Pico 2 Cortex-M33 and Pico 2 Hazard3 run the same sampling guest
assertions for latest-value delivery, expiry and endpoint checks in CI.

The PReP and LEON3 CI checks for application-error recovery are distinct from
[native numeric-error recovery (#429)](https://github.com/pok-kernel/pok/issues/429).
[Framed queuing (#428)](https://github.com/pok-kernel/pok/issues/428) remains
open on both targets. The native priority-ceiling test runs on PReP; its
[LEON3 follow-up (#430)](https://github.com/pok-kernel/pok/issues/430) remains open.

Record unavailable or failing baseline behavior explicitly under
[#291](https://github.com/pok-kernel/pok/issues/291),
[#292](https://github.com/pok-kernel/pok/issues/292), or
[#293](https://github.com/pok-kernel/pok/issues/293).
For the Pico 2 and Cortex-M ports, keep build, emulator, and board results
separate. See [Pico 2 build and test notes](meson-rp2350.md) for the emulator
substitutions and hardware procedure.

## Shared fixture format

For new cases, register a stable Meson test name and a bounded guest image.
Assert exact return codes, payloads and OUT fields in the guest; add independent
cases for invalid parameters, modes and timeout behavior as applicable. Check
outputs only where the service defines them for that return code. Emit a
deterministic serial transcript, then shut down. The existing x86 runner
[`test-image.py`](../build-aux/test-image.py) requires a clean exit, the boot
marker and a matching transcript. Other targets can use their own boot
adapters but should keep the same guest assertions and expected behavior;
record differences only when the specification allows them.

Add the fixture name, interface, expected transcript and precise checks to
the matrix, then link it from the applicable service rows. Keep missing,
skipped, build-only and unverified cases separate from passes. Run the default
suite and verify that the required fixtures all ran:

```sh
meson setup build
meson test -C build --print-errorlogs
python3 build-aux/check-apex-baseline.py build/meson-logs/testlog.json
```

Phase 1 follow-ups: partition/process/timing (#288), IPC and synchronization
(#289), and health monitoring (#290). Target parity is tracked separately
in #291–#293.
