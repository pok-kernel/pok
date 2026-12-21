# ARINC 653 Part 1-5 implementation audit

Edition: ARINC 653P1-5 (December 2019). Scope: the configured single-core C
APEX implementations on x86, PReP, LEON3, STM32L475, Pico 2 Cortex-M33 and
Pico 2 Hazard3. This is a source and regression audit, not a conformance claim.
The [service inventory](../testsuite/arinc653/part1-5.json) is a snapshot at
its recorded revision; the [baseline](apex-baseline.md) describes the
cross-target fixtures. Do not treat either as proof of untested edge cases.

| Clause | Case | Evidence or open question |
| --- | --- | --- |
| 3.6.2.1.1 / 3.6.2.2.1 | Duplicate creation, creation in NORMAL, invalid direction/discipline | Aligned in the port-creation change. The sampling fixtures check duplicates and invalid direction; the reference sampling fixture also checks creation in NORMAL. The framed-queue fixture checks all these queue cases. Exact generic sampling size versus deployment configuration still needs review. |
| 3.6.2.1.2 | Sampling write length | Oversize returns INVALID_CONFIG, zero returns INVALID_PARAM. The sampling senders check both with unchanged delivery assertions. The generic APEX syscall checks length before narrowing or copying; the native interface is unchanged. |
| 3.6.2.1.3 | Empty sampling read | Fixtures check NO_ACTION, zero length, INVALID validity and unchanged message buffer. Freshness and delivery are separate checks. |
| 3.6.2.1.4 / 3.6.2.2.4 | Lookup | Fixtures check INVALID_CONFIG before creation and successful local lookup after creation. Native configured-name lookup is unchanged. |
| 3.6.2.2.2 / 3.6.2.2.3 | Queuing length and empty/timeout output | The framed-queue fixture checks oversize/zero send rejection and zero receive length on NOT_AVAILABLE/TIMED_OUT. |
| 3.6.2.2.2 / 3.6.2.2.3 | Blocking eligibility | Both framed backends reject error handlers and tracked ceiling-mutex owners only on the would-block path. STM32 and both Pico 2 handler and warm-restart fixtures explicitly check empty polling and rejection of a blocking receive with zero length. Reference-target queue regressions passed, but do not exercise handler denial or the ceiling-mutex-owner branch. APEX mutex services are absent; legacy non-ceiling mutex ownership is not tracked by this check. |
| 3.6.2.2.3 | Receive overflow | Configured local framed delivery applies backpressure instead of accepting and dropping a frame: the generic flush retains it at the source, while the direct FIFO refuses or blocks the send. Part 1-5 §2.3.5.8 permits unicast backpressure. The §3.6.2.2.3 requirement to return a frame with INVALID_CONFIG applies after actual receive-queue overflow; that notification is not implemented or verified for a transport that can drop incoming frames. |
| 3.6.2.2.1 / 3.6.2.2.2 / 3.6.2.2.3 | Queuing discipline | Both blocking framed creation paths now accept FIFO and PRIORITY. Priority sender order, priority receive order, and FIFO arrival order among equal-priority receivers are verified on all six targets. The direct FIFO now grants in arrival order, verified by a two-receiver fixture that disagrees with thread-ID order on STM32L475 and both Pico 2 ports. A separate two-sender fixture checks FIFO arrival order with a higher-priority later sender on all six targets. The generic path enqueues event waiters by priority and broadcasts on transfer. The opt-in `apex_framed_queue_waiter_probe` reproduced overtaking on x86, PReP, and LEON3: with FIFO scheduling, a later higher-priority waiter received the first frame. Default scheduling happened to pass. The generic backend now queues framed waits in FIFO order and reserves the head frame or source slot before making its owner runnable. The targeted ordering probe and baseline queue transcript passed on all three generic targets. Dedicated generic warm-restart cleanup tests now pass (see below). The source-order fixture verifies that the two blocked senders are served in arrival order, despite the later sender having higher priority. Clear with a receive grant and STOP after a receive grant pass on all six targets. The STOP fixture checks that the receiver becomes dormant and another worker receives both frames in order. FIFO payload order does not verify FIFO waiter order. |
| 2.3.2.2 / 3.4.2 | Partition restart, framed wait lifetime | The generic backend unlinks old waiters and abandons their grants before reusing process IDs. The warm-restart fixtures verify both a blocked receiver and a cleared frame reserved for a suspended receiver on x86, PReP, and LEON3. The direct FIFO drops old waits and grants on restart; its cold-restart fixture covers an ungranted receiver, not a held grant. |
| 3.6.2.2.6 | Queue clear | Framed fixture covers invalid ID, source rejection, empty clear without waking a receiver, and discarding a populated destination. It also checks that a finite receive after populated clear times out with zero length. This reproduced a stale empty flag on x86; the fix passed all six targets. The clear-with-grant fixture on all six targets checks that a higher-priority peer cannot take the reserved head frame, clear removes all unassigned frames, and the original receiver still gets the head. |

Continue service-by-service through partition, process, time, local IPC
(buffer, blackboard, semaphore, event, mutex), and health monitoring. Record
missing/stub services and configuration limits separately from deviations in
implemented services. Align observable behavior before consolidating code.


## Reproducing generic FIFO waiter overtaking

Configure with `-Dapex_framed_queue_waiter_probe=true` (and
`-Dprep_apex_framed_queue=true` on PReP or
`-Dleon3_apex_framed_queue=true` on LEON3). On x86 run
`meson test -C BUILD apex_framed_queueing_waiter_order`.
For the cross builds, build `apex_framed_queueing_waiter_order-pok.elf`
and use the same QEMU machine settings as the baseline framed fixture.
The intended transcript is
[`apex-waiter-order-expected.txt`](../examples/middleware-queueing/local_impl/apex-waiter-order-expected.txt).
The second-arrival payload assertion fails on all three generic targets at
`e5f544d7` and passes with reservations. The probe remains opt-in while
reservation lifecycle tests are incomplete.


The same opt-in option builds `apex_framed_queueing_clear_grant` on
x86, PReP, and LEON3. Its expected output is
[`apex-clear-grant-expected.txt`](../examples/middleware-queueing/local_impl/apex-clear-grant-expected.txt).
STM32L475 and both Pico 2 ports use the same guest assertions in
`yaml-framed-queue-clear-grant-probe` (with the `-qemu` suffix on Pico).


The same option builds `apex_framed_queueing_stop_grant`, with expected
output in the [STOP transcript](../examples/middleware-queueing/local_impl/apex-stop-grant-expected.txt).
STM32L475 and both Pico 2 ports use the same assertions in
`yaml-framed-queue-stop-grant-probe` (suffix `-qemu` on Pico).


The same option builds `apex_framed_queueing_sender_order`, with expected
output in the [sender-order transcript](../examples/middleware-queueing/local_impl/apex-sender-order-expected.txt).
STM32L475 and both Pico 2 ports use the same assertions in
`yaml-framed-queue-sender-order-probe` (suffix `-qemu` on Pico).


## Restart audit scope

Part 1-5 §2.3.1.4.1.1 makes the initial-context differences between cold
and warm start system-specific. §2.3.2.2 explicitly ends the lifetime of
previously created processes on either restart. The immediate queue
requirement is therefore to remove the restarting partition's waiter
records and in-flight grants without changing a live peer's waiter
state. Do not treat the direct backend's endpoint recreation behavior as
a normative requirement to discard peer messages or reset every
connection. Audit endpoint lifetime and queued-message retention
separately. If a previously cleared queue retained a frame only for a
specific grant, that frame must not reappear after its grant is abandoned.

Part 1-5 §3.2.1 distinguishes a restart explicitly requested by the
partition through `SET_PARTITION_MODE` (`PARTITION_RESTART`) from an
automatic partition-level health-monitor recovery
(`HM_PARTITION_RESTART`). A warm restart requested by an application error
handler is still an explicit partition request. The warm-recovery fixtures
check that cause; the small-port framed queue cold-recovery fixture checks
the automatic cause. These assertions do not establish support for every
mode transition or verify generic framed-queue cleanup end to end.

On x86, PReP, and LEON3, the opt-in `arinc653_queue_restart` and
`arinc653_queue_restart_grant` fixtures exercise explicit warm restart.
They cover a blocked receiver, a frame reserved for a suspended receiver
and then cleared, and a fresh timed receive using the same process ID.
The cleared frame must not become visible again after restart. These
fixtures exercise the configured generic endpoint-retention behavior;
they do not establish it as the required policy for all deployments.


### Endpoint lifetime and retained messages

Part 1-5 §2.3.5.8 distinguishes resources provisioned at module startup
from the application operation that creates a port association.
§3.6.2.1.1 and §3.6.2.2.1 require an empty port on successful creation and
allow `NO_ACTION` for an already created port. The reviewed clauses do not
establish a single reset policy for existing port associations.

- Generic queueing and sampling keep existing associations and storage on
  partition restart. The generic warm-restart queue tests rely on the
  duplicate-create result; they do not prove queue retention for every
  configuration.
- Direct sampling also leaves its associations and last sample intact.
  Direct framed queueing now retains the existing association and ordinary
  frames too. Cold-restart tests on STM32L475 and both Pico 2 ports cover
  both an empty queue with a blocked receiver and a populated queue with
  no waiter. Both check lookup and duplicate creation after restart. The
  populated test receives the peer's original frames in order, exactly once.
- The populated probe reproduced loss of the association before the fix:
  the ring survived but reopening the endpoint would have been reported as
  a fresh creation. Retaining the association avoids that contradiction
  without discarding messages accepted from the peer.

### Timed queue operations during initialization

Part 1-5 §2.3.1.4.1 gives the initialization process implicit ownership of
the preemption lock. The ordinary paths in §3.6.2.2.2 and §3.6.2.2.3
attempt an immediate transfer before applying the mutex-owner restriction
on queuing a waiting process. Both POK framed backends now treat
initialization as ineligible to block, not as an invalid timeout.
The restart fixtures assert `INVALID_MODE`, zero length, and no data copy
for a timed receive on an empty port during initialization on all six
targets. The populated direct-port restart fixtures also verify immediate
success with a nonzero timeout. Shared initialization-time send assertions
pass on all six targets: the first two timed sends succeed, a third
returns `INVALID_MODE` without creating a waiter, and both accepted
frames survive cold restart in the direct-port fixture.

### Configured sampling-port creation

The generic APEX creation syscall checks exact capacity and direction when
a deployment supplies `POK_CONFIG_APEX_SAMPLING_PORTS` (indexed by local
port ID). The reference sampling deployments supply both attributes.
Legacy deployments without the metadata retain caller-supplied capacity and
direction; their generator migration is not complete. Native creation
keeps its existing ABI. The APEX syscall carries the full 64-bit refresh
period rather than narrowing it to a native syscall word.

The configured APEX tests passed on x86, PReP, LEON3 and both Pico 2
ports. They reject undersized, oversized and wrong-direction creation.
The generic sender additionally verifies a refresh period above 32 bits.
The native x86 sampling fixture passed. The generated STM32 sampling
fixture also passes after the direct-publication fix below.

### Sampling before destination creation

Part 1-5 §2.3.5.8 does not guarantee delivery to an uninitialized channel
endpoint, and §3.6.2.1.1 requires a newly created sampling port to be
empty. The STM32 source-first fixture exposed a direct-backend mismatch:
a write reached the shared sample store before the receiver created its
port. The empty-read assertion returned, and the guest's return reached a
privileged idle fallback, producing the misleading MPU instruction fault.

Direct sampling now publishes only after the configured destination is
open. The source-first STM32 fixture explicitly writes before creation,
verifies the empty destination with the existing assertion, then verifies
a later sample and its expiry. Both Pico fixtures passed the same
post-creation delivery and expiry checks. Already-open associations and
samples are not reset by this change.

### Sampling status and last-read validity

Part 1-5 §3.6.2.1.5 requires `LAST_MSG_VALIDITY` to describe the last
message read, rather than a new freshness check. Both APEX backends
now cache the result of the last read. A new arrival and the passage
of time do not change that result. The generic native middleware status
still reports current freshness.

The three generic fixtures check that status remains INVALID before the
first read and reports VALID after it. STM32L475 and both Pico 2 ports
also verify that status remains VALID after expiry until the next read
returns INVALID. The native x86 sampling fixture passed unchanged.

### Sampling refresh period

Part 1-5 §3.6.2.1.1 requires the supplied refresh period to be in range;
unlike capacity and direction, it does not require equality with a
configuration-table value. The generic and direct APEX implementations
both preserve the request in nanoseconds. The direct channel configuration
still accepts the legacy `refresh_us` metadata; it does not constrain the
period selected by standard sampling-port creation. The separate lab mode
device is unchanged.

STM32L475 and both Pico 2 fixtures reject zero and negative refresh periods,
then open at 40,000,001 ns even though the deployed channel lists 100 ms.
They verify exact status, expiry before 100 ms, and that duplicate creation
with the legacy period does not change the stored period.

### Sampling read port IDs

Part 1-5 §3.6.2.1.3 requires INVALID_PARAM when an ID does not identify
an existing port of the caller. The generic APEX read now validates the
full ID before converting to the native port type, and direct sampling
rejects unopened ports as invalid IDs rather than invalid modes. The
six APEX fixtures verify that an out-of-range ID returns INVALID_PARAM
without modifying the message buffer, length, or validity. The native
x86 sampling fixture passed with its existing ABI.

### Framed port priority discipline

Part 1-5 §2.3.5.9 orders blocked processes by the discipline selected at
port creation. Both blocking framed backends select the highest current
priority for PRIORITY and use arrival order for ties. This does not
reorder payloads already buffered. The existing FIFO transit order and
the priority variant passed on all six targets: FIFO receives `1,2,3,4`,
and PRIORITY receives `1,2,4,3`. Native byte queues and polling-only
direct queues retain their existing FIFO-only configuration.

The paired priority receiver regressions verify that a later,
higher-priority waiter gets the first frame, while a later equal-priority
waiter does not overtake the first. The first arrival has the higher
process ID, so a tie cannot pass just by choosing the lowest ID. Both
cases and the FIFO receiver control passed on all six targets.

### Configured framed queue creation

Part 1-5 §3.6.2.2.1 requires the requested capacity, depth and direction
to match the deployment. The generic framed path now enforces those
attributes for deployments supplying `POK_CONFIG_APEX_QUEUEING_PORTS`
(indexed by local port ID), as the direct backend already does with its
channel configuration. The handwritten queue and recovery deployments
supply the table. Legacy deployments without it still fall back to
caller-supplied attributes; they are not covered by this check.
Native byte-queue creation is unchanged.

Both sender-order variants on all six QEMU targets reject mismatched
size, depth and direction, leave lookup unsuccessful after the failed
calls, and then create and use the queue successfully.

### Unopened framed queue IDs

Part 1-5 §3.6.2.2.2, §3.6.2.2.3, §3.6.2.2.5 and §3.6.2.2.6 return
INVALID_PARAM if the ID does not identify an existing queuing port of
the caller. The direct backend now makes that distinction for unopened
or unowned ports. INVALID_MODE remains appropriate for the wrong
direction on an existing port. FIFO and PRIORITY fixtures on all six
targets reject send, receive, status and clear before creation and check
that rejected receive and status calls do not overwrite outputs.

### Time wait caller eligibility

Part 1-5 §3.4.2.1 and §3.4.2.2 prohibit TIMED_WAIT and PERIODIC_WAIT in
an error handler or while the caller owns a mutex. The APEX paths now
check caller eligibility before scheduling a wait (including a zero
TIMED_WAIT), without changing the native sleep API. The recovery
fixtures assert INVALID_MODE for all three calls on all six targets.
The conversion unit test also verifies the return-code translation.
A dedicated ceiling-mutex caller regression and a zero-delay
same-priority scheduling regression remain open.

### Zero-delay TIMED_WAIT

Part 1-5 §3.4.2.1 requires a zero delay to yield to ready peers of the
same current priority, not to start a timer wait. The APEX syscall now
uses a shared local dispatch operation on all six targets. The caller
remains runnable, FIFO policies place it behind its same-priority peers,
and a lower-priority peer alone does not force a switch. Native zero-delay
sleep is unchanged.

The x86, PReP, and LEON3 time fixtures verify an equal-priority handoff
under both FIFO and round-robin. The STM32L475 and two Pico 2 ready-peer
fixtures distinguish a lower-priority ready peer from a same-priority
one. All twelve focused checks passed, including the three existing
small-port timed-sleeper controls. The follow-up three-process regression verifies that both ready
equal-priority peers run before the first caller resumes. It passed under
FIFO and round-robin on x86, PReP, and LEON3 without changing the transcript.

The ceiling-mutex fixture now also verifies time-wait rejection on x86,
PReP and LEON3. A periodic process acquires a native ceiling mutex and
checks that positive and zero TIMED_WAIT and PERIODIC_WAIT all return
INVALID_MODE before releasing it. Its periodic configuration ensures
the PERIODIC_WAIT assertion exercises the owner check rather than the
aperiodic-process check. The original mutex transcript is unchanged.
The small-port deployments do not expose this ceiling-mutex fixture;
this evidence is not a claim of APEX mutex service support.

### Periodic wait time bounds

Part 1-5 §3.4.2.2 requires PERIODIC_WAIT to return INVALID_CONFIG when
the release/deadline calculation is out of range. The APEX path checks
the next release and finite deadline against the signed nanosecond range
before changing the process state. Native period-end behavior is
unchanged. Host unit tests cover overdue release alignment, the exact
boundary, release and deadline overflow, and return-code translation.
Normal periodic-wait regressions passed on all six QEMU targets;
overflow was checked in the unit tests, not by advancing guest clocks.

### Timed wait deadline bounds

Part 1-5 §3.4.2.1 requires INVALID_PARAM when the delay is out of range.
For positive APEX waits, all six targets now check that adding the
rounded delay to the current time fits the signed nanosecond clock
before blocking. Native sleep and the APEX zero-delay yield are
unchanged. Host tests verify the exact limit, overflow, and return-code
translation. Normal timing regressions passed on all six QEMU targets;
overflow was tested in the host unit tests rather than in a running guest.

### Periodic start from NORMAL

Part 1-5 §3.3.2.7–8 requires a started periodic process to wait for its
first release. The generic APEX start path previously set a release time
but left the process dormant. It now enters the scheduler's release-wait
state, as the small ports already did. The generic process fixture
observes WAITING and verifies both the first release and a subsequent
PERIODIC_WAIT. That fixture and the small-port start controls passed.
First-release alignment to a configured processing-start window
(§2.3.1.3 and §2.3.2.2.1.3) remains open.

### Start deadline bounds

In NORMAL mode, APEX START and DELAYED_START now check the computed
release and finite deadline before resetting context or changing state.
An out-of-range calculation returns INVALID_CONFIG. DELAYED_START also
rejects a periodic delay greater than or equal to the period, comparing
the original nanosecond value before conversion. Native start semantics
are unchanged.

The six-target fixtures exercise deadline overflow from a large finite
capacity and verify that the rejected process remains DORMANT. They
also exercise the equal-to-period rejection and successful starts.
Processing-start window alignment and deadline calculation on entry
to NORMAL remain separate audit items.

### Periodic processing-start window metadata

Part 1-5 §2.3.1.3 and §2.3.2.3 require periodic first releases to use
designated partition windows. YAML deployments can now mark a slot
`periodic_start: true`. If any slot declares the field, all scheduled
partitions must have at least one marked slot and the positive slot
durations must span the major frame. Legacy YAML emits no new metadata.
A host-tested helper selects the next marked window, including frame
wraparound, and rejects an out-of-range timestamp.

Periodic APEX START and DELAYED_START invoked in NORMAL now use the next
marked window as the base for the first release. The requested delay is
added to that base, then the existing deadline bounds are checked before
changing the process state. Deployments without the metadata retain the
previous behavior.

The x86, PReP, and LEON3 process fixtures verify that both calls wait for
a marked window after an unmarked slot, and that the next PERIODIC_WAIT
still works. The STM32L475 and both Pico 2 periodic fixtures verify the
marked-window release for DELAYED_START and the next PERIODIC_WAIT.
Unmarked aperiodic start controls passed on all three targets as well.
In marked deployments, pending periodic starts on entry to NORMAL use
the same window base. The transition validates their first releases and
finite deadlines before changing mode; overflow is reported to partition
health monitoring as ILLEGAL_REQUEST. STM32L475 and both Pico 2 fixtures
exercise the delayed startup release directly. The x86, PReP, and LEON3
process fixtures directly verify a zero-delay START issued during
initialization, including the first marked release and the following
PERIODIC_WAIT.

Aperiodic APEX starts pending on entry to NORMAL now share one transition
timestamp, validate release and finite deadline bounds before changing
mode, and set infinite deadlines explicitly. Native aperiodic starts are
unchanged. STM32L475 and both Pico 2 modes checked a finite delayed-start
deadline via GET_PROCESS_STATUS. x86, PReP, and LEON3 checked the infinite
deadline after START.

The startup-overflow fixtures on x86, PReP, and LEON3 verify that both
aperiodic DELAYED_START and periodic DELAYED_START with an overflowing
finite deadline report ILLEGAL_REQUEST to the partition health-monitor
callback before entering NORMAL. The periodic case uses a finite period
and capacity that fit on their own but exceed the deadline range when
added to the marked first release. With the test callback returning,
the guest observes INVALID_MODE and its original initialization mode.
STM32L475 and Pico 2 in Cortex-M33 and Hazard3 modes pass both cases
using the same guest, callback, and expected transcript. These are QEMU
checks with a test callback, not hardware recovery tests.

### Full-width APEX start delay

The six configured APEX implementations now pass the original 64-bit
nanosecond delay to the scheduler. They no longer reject delays above
the native 32-bit microsecond limit or round APEX delays to microseconds.
The native delayed-start interface retains its microsecond ABI.

All six targets verify that a 4,294,967,296,001 ns delay is accepted
and leaves the process WAITING. The x86, PReP, and LEON3 fixture uses
infinite capacity; STM32L475 and both Pico 2 modes use a finite capacity
and check that the public deadline matches the delay plus capacity
within the clock readings bracketing the call. All six targets verify
that the same delay with a very large finite capacity reaches the
deadline check and returns INVALID_CONFIG. These tests do not wait for
the long delay to expire.

### STOP before a scheduled release

Part 1-5 §3.3.2.9 requires STOP to cancel the target process's timers.
The APEX stop path now accepts a process waiting for a delayed start
or a periodic release. It still routes IPC waits through their dedicated
cancellation paths. The delayed-start marker is cleared after release
or stop so it cannot make a later unrelated wait eligible.

All six targets verify cancellation of an aperiodic first release, no
execution at the canceled deadline, DORMANT status, NO_ACTION on a
second STOP, and a successful subsequent delayed start. STM32L475 and
both Pico 2 modes also exercise cancellation of a periodic first release.
All six targets also verify STOP during partition initialization:
canceling a pending delayed start leaves the process DORMANT, a repeat
returns NO_ACTION, and the canceled process's otherwise overflowing
deadline does not prevent entry to NORMAL.

### STOP of the caller or a suspended peer

Part 1-5 §3.3.2.9 makes STOP on the caller INVALID_PARAM; STOP_SELF
is a separate service. STOP of an ordinarily suspended peer succeeds
and leaves it DORMANT. The process and ready-peer fixtures verify both
cases on all six QEMU targets, including that the caller continues and
the stopped peer does not run. Existing ready-peer STOP and STOP_SELF
assertions still pass.

### RESUME of ordinary processes and timer waits

Part 1-5 §3.3.2.7 specifies NO_ACTION for an unsuspended aperiodic
process, INVALID_MODE for a dormant or periodic process, and
INVALID_PARAM for the caller's own ID. The ordinary worker path now
distinguishes these cases from a genuinely suspended timer wait.

All six targets verify NO_ACTION for an unsuspended TIMED_WAIT sleeper
and INVALID_MODE for a periodic process awaiting its first release.
The STM32L475 and Pico 2 fixtures also directly verify NO_ACTION for an
unsuspended aperiodic delayed start. IPC-specific return codes and
faulted processes are separate audit items.

### RESUME of unsuspended IPC waiters

Part 1-5 §3.3.2.7 specifies NO_ACTION when an aperiodic waiter was not
suspended. The direct event and framed FIFO paths now return that result
without changing the pending wait. The shared event lifecycle checks
this on all six QEMU targets. The framed receiver suspension fixture
checks both the result and the unchanged waiter count on STM32L475
and both Pico 2 modes. The semaphore lifecycle fixtures now directly
verify NO_ACTION and unchanged WAITING state for an unsuspended
semaphore waiter on all six targets. The existing grant checks still
pass; no semaphore runtime change was needed.

### SUSPEND and RESUME during an aperiodic delayed start

Part 1-5 §3.3.2.6–7 allows suspending an aperiodic process waiting on a
delayed start. Resuming it before its release leaves the original
delay pending. The scheduler now recognizes these waits in the existing
suspended-timer path, without changing periodic eligibility.

All six QEMU targets verify successful suspension, NO_ACTION on repeat
suspension, and continued WAITING after an early RESUME. They also verify
that a pending periodic start still rejects suspension. The process
and restart fixtures now also verify that an aperiodic process stays
WAITING beyond its suspended release and runs only after RESUME on all
six targets. No runtime change was needed for the expiry case.

### Periodic eligibility on IPC suspend and resume

The direct event and framed FIFO dispatchers now reject SUSPEND and
RESUME for a periodic process, matching the ordinary scheduler path
(Part 1-5 §3.3.2.6–7). The shared event fixture verifies INVALID_MODE
for both calls on a periodic process already blocked on the event,
and verifies that the wait remains intact until STOP, on all six QEMU
targets. Framed FIFO and semaphore lifecycle controls passed on
STM32L475 and both Pico 2 modes. A separate periodic FIFO variant now
verifies INVALID_MODE for both calls, one receiver still queued, and
subsequent delivery of both frames in order on all three direct targets.
The aperiodic FIFO suspension case remains unchanged.

### SUSPEND of a ceiling-mutex owner or waiter

The APEX SUSPEND kernel path now checks tracked ceiling-mutex ownership
and queue membership before changing the target's state, as required by
Part 1-5 §3.3.2.6. The ceiling fixture uses the APEX syscall selector
with native thread IDs to verify INVALID_MODE for a sleeping owner and
a contending waiter on x86, PReP, and LEON3. The original owner priority,
handoff, and restoration assertions still pass. This does not claim
coverage for mutex types whose ownership is not tracked, or for ports
that do not expose the ceiling-mutex fixture.

### CREATE_PROCESS timing attribute validation

Part 1-5 §3.3.2.3 requires INVALID_PARAM for out-of-range timing
attributes and for a time capacity greater than the finite process
period. POK now rejects periods or capacities below the infinite
sentinel and finite capacities greater than a positive period, before
allocating a process. All six QEMU targets check these three cases,
verify that the output ID is unchanged, and proceed with valid
process creation. Partition-period multiples remain a separate audit item.

The process and ready-peer fixtures also verify INVALID_MODE when
creating a uniquely named process with valid attributes in NORMAL,
with a free slot available and the output ID left unchanged. This
passes on all six QEMU targets using the existing kernel mode guard.

### CREATE_PROCESS stack-size validation

Part 1-5 §3.3.2.3 requires INVALID_PARAM for out-of-range stack sizes.
The shared wrapper rejects zero. The reference targets now check their
fixed slot limit at the APEX syscall boundary; STM32L475 and Pico 2
already check their configured slot limits. Native creation and the
fixed slot allocation policy are unchanged. All six QEMU targets
reject zero and an oversized request without changing the output ID,
then successfully create the valid processes.

GET_PROCESS_STATUS now reports the accepted STACK_SIZE attribute rather
than the implementation's slot size. All six QEMU targets check a
1,536-byte request while the process is DORMANT. Native thread status
still reports the allocation size; allocation itself is unchanged.

Partition-period multiple validation is still open. POK currently
initializes each partition's reported period from the major frame;
the YAML processing-start markers do not specify a separate partition
period. Enforcing a major-frame multiple without reviewing that model
would reject existing fixtures that use shorter process periods.

YAML now supports an optional `partitions[].period` independent of the
major frame. The generator accepts positive periods within the APEX time
range that divide the major frame. It emits PARTITIONS_PERIODS only
when explicitly configured, with zero entries for omitted periods.
Doctests verify metadata emission and rejection of invalid periods;
an existing marked deployment generates a byte-identical legacy header.
The kernel now uses explicit period metadata for GET_PARTITION_STATUS
and rejects a finite CREATE_PROCESS period that is not a multiple with
INVALID_CONFIG. Deployments without an explicit period retain their
legacy reporting and creation behavior. All six QEMU targets reject
a nonmultiple without modifying the output ID, then create and run a
valid periodic process. The fixtures now also verify
GET_PARTITION_STATUS with a period shorter than the major frame:
100 ms versus 200 ms on x86, PReP, and LEON3, and 40 ms versus 80 ms
on STM32L475 and both Pico 2 modes.

For explicitly configured shorter periods, the YAML generator requires
one regularly spaced periodic_start window per period. Generator
tests cover a valid cadence, missing markers, and incorrect spacing.
For an explicit period, GET_PARTITION_STATUS now reports DURATION per
period instead of summing the major frame. With no separate duration
declaration, the YAML generator derives the minimum allocation across
the marked periods, counting window overlaps across frame wraparound.
Legacy partitions without an explicit period keep their major-frame
allocation. Generator tests cover unequal allocations and wraparound;
QEMU tests on all six targets verify the reported duration with two
partition periods per major frame.

### Full-width APEX timed waits

TIMED_WAIT now forwards the original nonnegative 64-bit nanosecond
delay. The checked sleep dispatchers validate the wake-up deadline
before blocking. Native microsecond sleep, the legacy APEX syscall flag,
and zero-delay yielding are unchanged.

The host wrapper test checks exact forwarding, including one nanosecond
and a value above the old native limit. The STM32L475 and Pico 2
timed-sleeper fixtures directly verify that a wait above that limit
blocks and can be canceled. The x86, PReP, and LEON3 process fixture
now also observes a long APEX waiter in WAITING and verifies that STOP
moves it to DORMANT without letting the wait return. All six targets
verify rejection of an overflowing wake-up deadline. No test waits
for the long delay to expire.
