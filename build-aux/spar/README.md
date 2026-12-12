# Spar AADL prototype

This optional x86/QEMU path generates the deployment, routing tables,
partition configuration, array type, periodic jobs and callback wrappers
from the selected example’s AADL model and POK's AADL property library.
It does not run Ocarina or RAMSES or consume their output. Meson links the
generated sources with the existing POK kernel, libpok and handwritten
`send.c` / `receive.c` callbacks.

The supported cases are `data-arrays`, `arinc653-queueing`,
`arinc653-sampling`, and `ramses-queueing` (the `model_ramses.aadl`
extension of the queuing model). The latter uses the existing RAMSES test
payload written in C, not RAMSES-generated code. Expected output comes from
the corresponding existing smoke test.

From the POK root, with Cargo, Meson, Ninja, PyYAML and x86 QEMU installed:

```sh
cargo build --locked --manifest-path tools/pok-aadl/Cargo.toml
build-aux/spar/test-examples tools/pok-aadl/target/debug/pok-aadl /tmp/pok-spar-tests
```

The CLI takes a qualified AADL root, a new output directory, and one or more
AADL files. Example names and fixture paths are confined to the test harness.

The runner accepts optional example names after the new output directory.
Ordinary POK builds do not need Cargo. CI runs all nine variants.

The tests check array contents and padding, queue ordering, or a valid
guest shutdown.

The backend also supports the five remaining CI examples: local buffer,
blackboard and event IPC, initialization callbacks in partitions-threads,
and numeric-fault warm restart in exceptions-handled. The events case
generates a smoke-test sender and uses the existing handwritten receiver
callback. The recovery path handles the tested numeric exception, not the
full AADL recovery policy.

This is an example-specific backend, not a general AADL translator.
Stack sizes and resource profiles use prototype defaults.

For the separate portless, single-thread-per-partition ARM deployment, see
[From AADL to execution](../../doc/meson-arm.md#from-aadl-to-execution).
