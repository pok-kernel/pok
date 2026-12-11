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

## Dispatch semantics

- **Synchronous:** `POK_SCHED_FIFO_NONPREEMPTIVE` dispatches the oldest
  ready process, regardless of priority. It keeps the running process
  until that process blocks, stops, completes its period, or exhausts
  its budget. The module can still switch partitions at a slot boundary;
  on reentry an unfinished runnable process resumes.
- **Ravenscar and Queued-Buffer:** `POK_SCHED_FIFO` dispatches the highest
  effective priority first. Equal-priority processes run in arrival order
  without time slicing. A strictly higher priority preempts; the
  preempted process retains its position among its peers.
- A blocked process reenters at the tail when it becomes ready; resuming
  an already-ready process does not move it. Changing a ready process's
  priority in the preemptive policy places it at the tail of the new
  priority. Deferred releases are ordered by scheduled release time, with
  simultaneous releases discovered in the same scan ordered by thread ID.

These policies are currently available on single-processor deployments.
The QEMU `sched_fifo` test checks ordering, preemption at resume and at
timed and periodic releases, and non-preemptive continuation across
partition-window boundaries.

## Ocarina deployment regression

The model declares a `POK_FIFO::Policy` for each partition and supplies
the runtime `Priority` values alongside the simulation annotations.
The pinned Ocarina 2021.1 ARINC653 backend always writes RR, so the
generation wrapper lowers the explicit annotations from normalized AADL
and cross-checks the header's slot-to-partition mapping before replacing
its scheduler entries.

```sh
build-aux/ocarina/test-sigada09-schedule /tmp/pok-sigada09-regression
```

This checks generated x86 and legacy PowerPC/PReP deployments, including
the scheduler table, priorities, and the 200/200/100 ms windows. It uses
a scratch compatibility copy for old slot and memory-access properties
and for the backend's unsupported ceiling enumerator. This does **not**
make the resulting application a faithful runnable port: generated
Ravenscar calls still pass the shared address without the required
lock/unlock operations. The source model retains its locking policy.
Follow [#211](https://github.com/pok-kernel/pok/issues/211) for immediate
ceiling locking and [#192](https://github.com/pok-kernel/pok/issues/192)
for full case-study validation.
