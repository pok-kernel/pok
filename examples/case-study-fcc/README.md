# FCC: archived two-node case study

**Disposition: historical reference only for both x86 nodes.**
The pilot and position AADL and C sources are preserved unchanged.
`Makefile.legacy` records the former build inputs; it is not a supported
build path. Neither node is part of the aggregate examples build, and there
is no supported Meson build or QEMU payload test. See
[#189](https://github.com/pok-kernel/pok/issues/189).

## Generation evidence

With Ocarina 2021.1 on PATH, run the following in a scratch directory
containing a copy of this example's AADL files. It generates both nodes
without running either the example or the generated Makefiles:

```sh
ocarina -aadlv2 -f -g pok_c \
  main.aadl types.aadl runtime_position.aadl partitions_position.aadl \
  runtime.aadl threads_position.aadl threads.aadl subprograms_position.aadl \
  runtime_pilot.aadl rtl8029.aadl pilot_partitions.aadl subprograms_pilot.aadl \
  pilot_threads.aadl memories.aadl
```

Check `generated-code/{pilot_kernel,position_kernel}/kernel/deployment.h`:

- Pilot emits seven 500 ms slots, allocating partitions 0 through 6, in a
  declared 1,000 ms frame. The slots total 3,500 ms.
- Position emits two 500 ms slots in a 1,000 ms frame. The AADL binds
  `position_netif` to `partition_netif`, but neither slot is allocated to
  it: the slots name only negotiation and device computation.
- The six pilot application process implementations have no application
  thread instances. The callbacks in `pilot.c` and `position.c` do not
  produce output values. The modeled request, feedback and error ports
  specify connectivity, not a representative application payload.

## Requirements for reinstatement

A runnable port needs the intended allocation and timing of both schedules,
application thread bindings, and a sourced callback/data contract that
specifies the expected request, feedback and error trace. Only then can a
Make-free two-node build and a QEMU link test verify that contract; successful
generation alone does not establish it.

From the repository root, point the schedule preflight at the scratch
output (set `out` to the scratch directory):

```sh
python3 build-aux/ocarina/check-schedule.py "$out/generated-code/pilot_kernel/kernel/deployment.h"
python3 build-aux/ocarina/check-schedule.py "$out/generated-code/position_kernel/kernel/deployment.h" --require-partition 2
```

The current pilot fails the frame check. The current position fails the
required-partition check: its generated network ports belong to partition
ID 2 (see the port enum and `POK_CONFIG_PARTITIONS_PORTS`). Confirm that
mapping again if the model's generated partition order changes.
