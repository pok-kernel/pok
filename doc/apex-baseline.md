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
evidence applies only to single-core x86/QEMU in this matrix. Native IPC
fixtures verify backend behavior, not APEX return codes or OUT parameters.
Other targets have boot, scheduling or generated-example coverage, not
equivalent evidence for these cases. No multicore profile is claimed.

The initial parity baseline is the configured sampling exchange and
numeric-error status cases through C APEX, plus the five named native IPC
backend fixtures. Extend those cases before treating another port as on par;
the existing cases alone are not the Phase 1 exit criteria.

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
