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
| PowerPC/PReP | Shared APEX FIFO and round-robin timing, partition status/mode, process lifecycle, sampling, event, semaphore, blackboard and buffer lifecycle, and framed queuing. Application-error and software arithmetic-error attribution and warm recovery; native priority-ceiling mutex fixture; generated SIGAda09 process and buffer checks. | Hardware floating-point fault handling or untested lifecycle variants. |
| SPARC/LEON3 | Shared APEX FIFO and round-robin timing, partition status/mode, process lifecycle, sampling, event, semaphore, blackboard and buffer lifecycle, and framed queuing. Application-error and divide-by-zero attribution and warm recovery; native priority-ceiling mutex fixture. | Hardware behavior or untested lifecycle variants. |
| STM32L475 | Cortex-M scheduling and MPU probes, configured APEX worker and timing, IPC, and health-monitoring fixtures described below. Generated sampling and polling FIFO examples. | The entire reference process lifecycle. |
| Pico 2 Cortex-M33 | UF2 build and scheduling/MPU recovery on the Cortex-M33 QEMU substitute, plus the configured APEX fixtures below. | The entire reference process lifecycle or RP2350 silicon behavior from QEMU alone. |
| Pico 2 Hazard3 | UF2 build and scheduling/PMP on QEMU RV32 virt, plus the configured APEX fixtures below. | The entire reference process lifecycle or Hazard3-specific hardware behavior from QEMU alone. |

All six targets use the same public APEX clock assertion. STM32L475 and
both Pico 2 ports verify configured APEX workers entering NORMAL,
TIMED_WAIT and PERIODIC_WAIT, sampling (latest value, expiry and endpoint
checks), blocking events and semaphores, blocking blackboard reads,
buffer send/receive and waiter lifecycle, framed-queue timeouts, waiter
lifecycle and recovery, and application-error attribution and public warm
restart. Process fixtures also check public `GET_MY_ID` and running
self-status, `STOP_SELF`, and nonzero `DELAYED_START` for aperiodic and
periodic workers, including delayed restart from the entry point after
`STOP_SELF`, and `SET_PRIORITY` without changing the base priority.
The event tests cover both outcomes around the deadline: an on-time grant
survives suspension, reset and expiry, whereas a late signal cannot
satisfy an expired wait. These deployments use bounded worker slots and
explicit resource opt-ins, not the entire reference deployment model or
an unrestricted syscall interface. They do not run the unchanged
six-slot reference event fixture. General ready-peer and timer-sleeper
`STOP`, `SUSPEND`, and `RESUME` are not exposed on the merged baseline:
the checked peer controls apply to the supported IPC wait paths.
See [#436](https://github.com/pok-kernel/pok/issues/436) for the blocking
IPC follow-up and [#467](https://github.com/pok-kernel/pok/pull/467) for the
framed-queue fixtures, including an on-time transfer delivered after a late
dispatch.

PReP and LEON3 both run the shared
[framed-queue fixture (#428)](https://github.com/pok-kernel/pok/issues/428),
[numeric-error recovery (#429)](https://github.com/pok-kernel/pok/issues/429),
and [priority-ceiling mutex checks (#430)](https://github.com/pok-kernel/pok/issues/430).
The PReP numeric case uses POK's software arithmetic trap; LEON3 uses
the native divide-by-zero trap.

### Physical validation

The STM32L475 and both Pico 2 modes separately passed
[public warm restart](https://github.com/pok-kernel/pok/pull/450#issuecomment-7889700422),
[blocked blackboard-reader lifecycle](https://github.com/pok-kernel/pok/pull/464#issuecomment-7891338205),
[blocking buffer and waiter lifecycle](https://github.com/pok-kernel/pok/pull/466#issuecomment-7891593060),
and [all seven framed-queue cases](https://github.com/pok-kernel/pok/pull/467#issuecomment-7892135228)
on the bench. The bench also verified
[delayed starts and delayed restart](https://github.com/pok-kernel/pok/pull/471),
[priority updates](https://github.com/pok-kernel/pok/pull/472#issuecomment-7892612566),
and [event grant across expiry](https://github.com/pok-kernel/pok/pull/473).
These results cover the cited deployments and commits;
they are not an inference from UF2 builds or emulator runs.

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
