# SIGAda09: x86 and PowerPC/PReP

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
a scratch compatibility copy for old slot and memory-access properties;
it checks deployment metadata, not execution on PowerPC.

## Immediate ceiling regression

The Meson/Ocarina x86 regression now lowers the Ravenscar data access
connections after generation. Both generated callers share one mutex for
`instancied_black`. Its ceiling is the maximum generated base priority of
its callers (4). The unprotected synchronous partition is not rewritten.
The compatibility pass retains the legacy read-only memory annotation for
model analysis. The generated POK deployment does not enforce that AADL
property; neither retained target is a memory-protection demonstration.

```sh
build-aux/ocarina/test-examples /tmp/pok-sigada09 case-study-sigada09
meson setup build-ceiling -Dpok_tests=mutex_ceiling
meson test -C build-ceiling --print-errorlogs
```

The generated guest checks the effective priority inside the protected
call and restoration after unlock. The separate kernel guest checks
preemption, nested ceilings, misuse and contended handoff. The API
(`pok_mutex_create_ceiling`) supports untimed, non-recursive mutexes on
single-CPU static-priority deployments. Nested locks must be released in
reverse order; a contended acquisition while holding another ceiling is
rejected. Protected code must not block or terminate while holding a mutex.
## Runtime coverage

Both retained variants build without POK Makefiles. The QEMU smoke tests
require a Ravenscar priority boost and restoration, followed by receipt of
the first two queued integers (`0`, then `1`). The x86 guest shuts down
after the second receipt; the PowerPC/PReP runner stops the periodic guest
at its timeout.

```sh
build-aux/ocarina/test-sigada09-prep /tmp/pok-sigada09-prep
```

The two producers can fill the three-element queue before the next consumer
release. Generated nonblocking sends drop new samples when full rather
than overwriting queued data; empty polls do not dispatch the consumer.
These are behavioral smoke tests, not exhaustive timing or isolation tests.
