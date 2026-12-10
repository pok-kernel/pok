# SIGAda09: scheduling and locking prerequisites

Section 6 of [*Validate, Simulate, and Implement ARINC653 Systems using
the AADL*](https://www.lip6.fr/Fabrice.Kordon/pdf/2009-sigada.pdf) documents
the design this example aims to illustrate:

| Partition | Policy | Window |
| --- | --- | --- |
| Synchronous | Non-preemptive FIFO; the schedule protects shared data | 200 ms |
| Ravenscar | Preemptive FIFO with immediate ceiling priority for shared data | 200 ms |
| Queued-Buffer | Preemptive FIFO with intra-partition ARINC 653 buffer communication | 100 ms |

The windows match the model's 500 ms frame. They are not a substitute
for the dispatch and mutual-exclusion policies *within* the partitions.

On both x86 and the legacy PowerPC/PReP variant (architecture/BSP
substitution only), Ocarina 2021.1 rejects the old slot and memory-access
property declarations before generation. Restoring those declarations in a
scratch copy of the tool's ARINC653 property set, without removing the
model's memory-access annotation, exposes the next failure: the backend
rejects the `priority_ceiling_protocol` enumerator.

Changing only that enumerator to `IMMEDIATE_PRIORITY_CEILING_PROTOCOL` in
the scratch model allows ARINC653-flavored generation for both targets, but
does **not** implement the paper's design. Generated kernel metadata selects
round robin for all three partitions, and generated Ravenscar task bodies
call their subprograms with the address of the shared data directly, without
ceiling lock/unlock operations. The syntax change was therefore not applied
to the retained model.

A faithful port must demonstrate non-preemptive dispatch for the first
partition, effective ceiling locking and preemptive FIFO for the second,
and preemptive FIFO with ordered buffer delivery for the third. Retain the
window order and memory-access intent while implementing and testing these
properties. Neither x86 nor PowerPC was built or booted by these probes.
See [#192](https://github.com/pok-kernel/pok/issues/192).

The scratch x86 and PowerPC headers both pass the schedule preflight
(set `out` to the target's scratch directory):

```sh
python3 build-aux/ocarina/check-schedule.py "$out/generated-code/module/kernel/deployment.h"
```

That checks only the module windows. Changing the generated scheduler
constant to `POK_SCHED_FIFO` would not fix dispatch:
`pok_partition_setup_scheduler` has no FIFO branch and falls back to
round robin. Likewise, the lock-object API stores the PCP selector at
creation but does not use it to raise or restore priority on lock and
unlock. A faithful port needs both kernel behavior and generator lowering,
not just a property spelling change.
