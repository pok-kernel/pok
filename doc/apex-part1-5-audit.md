# ARINC 653 Part 1-5 implementation audit

Edition: ARINC 653P1-5 (December 2019). Scope: the configured single-core C
APEX implementations on x86, PReP, LEON3, STM32L475, Pico 2 Cortex-M33 and
Pico 2 Hazard3. This is a source and regression audit, not a conformance claim.
The [service inventory](../testsuite/arinc653/part1-5.json) is a snapshot at
its recorded revision; its separate `follow_up_audit` section records
selected later cases by service and target without changing the historical
x86 CI fixture list. The [baseline](apex-baseline.md) describes the
cross-target fixtures. Do not treat either as proof of untested edge cases.

| Clause | Case | Evidence or open question |
| --- | --- | --- |
| 3.6.2.1.1 / 3.6.2.2.1 | Duplicate creation, creation in NORMAL, invalid direction/discipline | Aligned in the port-creation change. The sampling fixtures check duplicates and invalid direction; the reference sampling fixture also checks creation in NORMAL. The framed-queue fixture checks all these queue cases. Exact capacity and direction are verified for deployments with sampling metadata; legacy generic deployments without metadata still accept caller-supplied values. |
| 3.6.2.1.2 | Sampling write length | Oversize returns INVALID_CONFIG, zero returns INVALID_PARAM. The sampling senders check both with unchanged delivery assertions. The generic APEX syscall checks length before narrowing or copying; the native interface is unchanged. |
| 3.6.2.1.3 | Empty sampling read | Fixtures check NO_ACTION, zero length, INVALID validity and unchanged message buffer. Freshness and delivery are separate checks. |
| 3.6.2.1.4 / 3.6.2.2.4 | Lookup | Fixtures check INVALID_CONFIG before creation and successful local lookup after creation. Native configured-name lookup is unchanged. |
| 3.6.2.2.2 / 3.6.2.2.3 | Queuing length and empty/timeout output | The framed-queue fixture checks oversize/zero send rejection and zero receive length on NOT_AVAILABLE/TIMED_OUT. |
| 3.6.2.2.2 / 3.6.2.2.3 | Blocking eligibility | Both framed backends reject error handlers and tracked ceiling-mutex owners only on the would-block path. STM32 and both Pico 2 handler and warm-restart fixtures explicitly check empty polling and rejection of a blocking receive with zero length. The reference warm-restart fixtures also directly verify receiver-side handler denial on x86, PReP, and LEON3: polling returns NOT_AVAILABLE and a timed call that cannot proceed returns INVALID_MODE, both with zero length and no data copy. The checks cover an empty queue with a blocked receiver and a frame reserved for a suspended receiver; the handler leaves their state unchanged. On x86, PReP, and LEON3 the opt-in `arinc653_queue_restart_handler_send` fixture also verifies two immediate timed sends, NOT_AVAILABLE on a full poll, and INVALID_MODE for a timed send on the full source; occupancy stays at two and no waiter is queued. The same send assertions pass on STM32L475 and both Pico 2 modes in `small-apex-queue-handler-send`, with the existing handler and warm-restart fixtures unchanged. STM32L475 and both Pico 2 modes also verify that a timed receive by the handler consumes an available two-byte frame once, returns its actual length, and leaves trailing bytes untouched; subsequent empty polling and timed receives still return NOT_AVAILABLE and INVALID_MODE respectively. The same receive assertions pass on x86, PReP, and LEON3 in the opt-in `arinc653_queue_restart_handler_receive` fixture, with existing restart and send controls unchanged. The ceiling-mutex fixture on x86, PReP, and LEON3 verifies that a mutex owner can send immediately, that full-source and empty-destination polls return NOT_AVAILABLE, and that timed sends and receives which would block return INVALID_MODE without adding a waiter or changing queue occupancy. Rejected receives set length to zero without writing the data buffer. The fixture also verifies immediate timed receives while holding the ceiling mutex after the regular scheduler flush: both distinct frames arrive once, in FIFO order, with the correct length and untouched trailing bytes. The destination ends empty with no waiter. These mutex tests apply to the reference ports with ceiling-mutex support. APEX mutex services are absent; legacy non-ceiling mutex ownership is not tracked by this check. |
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
POK's native AADL generator emits the table from the payload layout and
route direction, in local port ID order. Ocarina's kernel port table does
not supply capacity; its generated native startup passes the size and
direction to the native API. Generic deployments without APEX metadata
still accept caller-supplied capacity and direction. Native creation
keeps its existing ABI. The checked-in sample-ada variant now declares
four-byte endpoints in the XML and kernel metadata and passes the XML's
15 ms source and 25 ms destination refresh periods in nanoseconds.
The Ada 95 i386 ABI probe passed and the XML-to-header mapping was checked;
the complete legacy sample was not booted. The APEX syscall carries the full 64-bit refresh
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
open. With a source-first schedule, the STM32 fixture writes before
creation, verifies the empty destination, then verifies a later sample
and its expiry. The checked-in AADL fixture currently schedules the
receiver first but still compiles the source-first sentinel write. See
the write validation follow-up below for the resulting fixture failure. Both Pico fixtures passed the same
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
returns INVALID. The opt-in `-Dapex_sampling_expiry_probe=true` fixture
now verifies that same sequence on x86, PReP, and LEON3: the sender stops
writing, the receiver waits beyond the final flush plus its refresh period,
then checks VALID before the stale read and INVALID afterward. The stale
read still returns the two original payload bytes. The default x86 transcript
and the native x86 sampling fixture passed unchanged.

The legacy `POK_GENERATED_CODE` flag no longer suppresses the APEX
sampling status syscall. It still suppresses the native status syscall.
The generated SPAR x86 receiver checks exact refresh, size, direction
and last-read validity after reading a valid sample, with the legacy
kernel flag enabled. The ordinary x86, PReP and LEON3 sampling fixtures
passed, as did the native x86 sampling fixture. The legacy Ada sample
itself was not booted.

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
Dedicated ceiling-mutex and zero-delay scheduling coverage is recorded below.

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
delay to the current time fits the signed nanosecond clock
before blocking. Native sleep and the APEX zero-delay yield are
unchanged. Host tests verify the exact limit, overflow, and return-code
translation. Normal timing regressions and host boundary tests passed. Later QEMU
coverage also checks overflow directly (see Full-width APEX timed waits).

### REPLENISH service availability

The C APEX implementation of Part 1-5 §3.4.2.4 is a stub: it returns
`NOT_AVAILABLE` without inspecting the budget or changing process state.
Builds with `POK_CONFIG_OPTIMIZE_FOR_GENERATED_CODE` omit that wrapper.
This is a missing service, not verified execution-budget handling.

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

The broader STM32L475 and Pico 2 scheduling fixtures still call
TIMED_WAIT with 2^32 microseconds in the only worker that can reach
their partition A success path, expecting immediate INVALID_PARAM.
That assumption predates full-width waits: the valid delay now blocks
the worker for about 72 minutes of guest time. The three dedicated
timed-sleeper fixtures passed fresh QEMU reruns, including direct
observation of WAITING, cancellation into DORMANT, and rejection of
an overflowing deadline. The broader fixtures and their transcript
verifiers were not modified.

### WAIT_EVENT caller eligibility

Part 1-5 §3.7.2.4.4 allows immediate success on an UP event and polling
on a DOWN event, but prohibits a blocking wait by an error handler
or a mutex owner. Both APEX event backends now check blocking eligibility
only before enqueueing and return INVALID_MODE when the caller cannot
block. The existing native event wait path is unchanged.

All six QEMU handler fixtures verify NOT_AVAILABLE for a down-event
poll, INVALID_MODE for a down-event finite wait, and NO_ERROR for
an up-event finite wait. The reference ceiling-mutex fixture also
verifies this behavior for an owner of a tracked ceiling mutex.

### Event recreation after warm restart

The shared single-core restart path now reclaims the restarting
partition's event lock objects, which previously remained initialized
and exhausted the event allocator on reinitialization. Other lock
object types and inter-partition queue retention are unchanged.
All six QEMU warm-restart fixtures create and set an event before
restart, then recreate it and verify that it starts down. Restart
with a blocked event waiter is not covered by this fixture.

### Direct WAIT_EVENT timeout width

The Cortex-M and Hazard3 public event wait now uses a checked 64-bit
nanosecond argument. The legacy microsecond entry remains available for
blackboard callers. All six QEMU targets park a waiter above the old
32-bit microsecond limit and release it by setting the event. The three
direct targets also reject a finite timeout that would overflow the APEX
deadline. All three legacy blocking-blackboard controls pass.

Reference WAIT_EVENT now also forwards nanoseconds exactly without
changing the native or internal microsecond adapters. All six targets
reject deadline overflow on a down event before queueing and still
complete the long finite wait on SET_EVENT. The reference fast path
now also validates a finite timeout on an up event without blocking.
All six QEMU targets reject overflow on an up event and verify that
the event stays up and accepts a subsequent valid finite wait.

### Event identifiers and public lookup

SET_EVENT, RESET_EVENT, and WAIT_EVENT now return INVALID_PARAM for an
ID that does not identify a created local event (Part 1-5 §3.7.2.4.2–4).
GET_EVENT_ID returns INVALID_CONFIG before creation without changing
the output ID, and returns the event's ID after creation (§3.7.2.4.5).
CREATE_EVENT still uses the configured name table internally.
The shared fixtures verify these cases on all six QEMU targets,
including negative, uncreated, and large positive IDs.
See [APEX event status](#apex-event-status) for GET_EVENT_STATUS coverage.

CREATE_EVENT now translates the kernel's mode rejection to INVALID_MODE
rather than INVALID_PARAM, and allocation failures to INVALID_CONFIG.
The shared fixtures verify duplicate creation returns NO_ACTION and
the existing ID, and creation of a different configured event in
NORMAL with a free slot returns INVALID_MODE. That rejection does not
write the output ID or make the event visible to GET_EVENT_ID.
These assertions passed on all six QEMU targets.

### Semaphore creation and public lookup

GET_SEMAPHORE_ID now returns INVALID_CONFIG for a configured name
before creation and leaves the output unchanged. CREATE_SEMAPHORE
still resolves configured names internally. It publishes the ID only
on success or duplicate creation and maps the allocator's NORMAL-mode
rejection to INVALID_MODE. All six QEMU targets verify lookup before
and after creation and rejection of a new semaphore in NORMAL with a
free slot. Existing semaphore lifecycle and grant checks still pass.

### WAIT_SEMAPHORE timeout width and bounds

The public wait now forwards the full nanosecond timeout. Values below
the infinite sentinel and finite deadlines that would overflow return
INVALID_PARAM before consuming a token or queueing a wait. The native
and middleware microsecond adapters retain their interfaces.

All six QEMU targets verify that invalid timeouts leave a token
available and that a waiter above the old 32-bit microsecond limit
can block and complete on a signal.

WAIT_SEMAPHORE now checks blocking eligibility only when no token
is available and the caller requests a wait. The shared lock-object
path rejects ineligible callers with INVALID_MODE. All six QEMU handler
fixtures verify NOT_AVAILABLE for an empty poll, INVALID_MODE for a
finite wait on an empty semaphore, and NO_ERROR for a finite wait
with a token available. The ceiling fixture on x86, PReP, and LEON3
now directly verifies those three outcomes for WAIT_SEMAPHORE and
WAIT_EVENT while the caller owns a tracked ceiling mutex. The
original mutex handoff and priority checks remain unchanged. The
other three targets do not expose this ceiling-mutex fixture.

### Semaphore recreation after warm restart

The shared single-core restart path reclaims partition-owned semaphore
slots as well as event slots. The warm-restart fixtures create a
semaphore with count zero, leave a token before restart, then recreate
it with count zero and verify that polling returns NOT_AVAILABLE. This
passes on all six QEMU targets.

The STM32L475 and Pico 2 warm-restart fixture also leaves a separate
semaphore grant outstanding for a suspended waiter. It verifies the
pre-restart signal is reserved, not available to a poll, and that
after restart the recreated semaphore delivers a fresh signal exactly
once. The reference warm-restart fixture now verifies the same
case on x86, PReP, and LEON3. It also leaves a separate ungranted
waiter queued and verifies that the recreated semaphore delivers a
fresh signal exactly once. STM32L475 and both Pico 2 modes now also
exercise the ungranted case using a second semaphore and the five-thread
test layout. All six QEMU targets verify both granted and ungranted
waiter cleanup across warm restart.

### Semaphore maximum-value lower bound

Part 1-5 §3.7.2.3.1 and the APEX semaphore value declaration allow
zero as the maximum when the initial count is also zero.
CREATE_SEMAPHORE now accepts that pair; SIGNAL_SEMAPHORE returns
NO_ACTION at the maximum even when it is zero (§3.7.2.3.3).
All six QEMU targets verify negative-maximum rejection without changing
the output ID, successful creation at zero, NO_ACTION on signal, and
NOT_AVAILABLE on the subsequent poll. Existing lifecycle transcript
checks still pass.

GET_SEMAPHORE_STATUS is a shared stub: it returns NO_ERROR without
populating the status record. Track it as a missing service rather than
a verified behavior or a port-specific difference.

### Semaphore waiter ordering

Part 1-5 §2.3.6.2.1 requires FIFO arrival order, or priority order
with FIFO ties. The reference semaphore lifecycle fixture now verifies
both grants in three cases: FIFO with the higher-priority process
arriving second; PRIORITY with the higher-priority process arriving
second; and PRIORITY with equal priorities and the higher process ID
arriving first. Both processes must be WAITING before the first signal.
All three cases pass on all six QEMU targets. The STM32L475 and Pico 2
fixtures also read each waiter's current priority while queued, and run
the ordering checks before both the existing suspension and STOP
variants. The fourth thread fits in the existing stack budget.
No scheduling behavior changed.
Part 1-5 §3.3.2.4 permits either policy when a blocked waiter's priority
changes after it has queued.

### Buffer send and receive parameter bounds

Part 1-5 §§3.7.2.1.2–3.7.2.1.3 require INVALID_PARAM for invalid
buffer IDs and invalid timeouts, and for send lengths outside 1 through
the buffer's maximum message size. The APEX wrappers now check the full
ID before narrowing, reject timeouts below the infinite sentinel, and
reject nonpositive send lengths. The APEX send backend rejects a length
above the message maximum before copying. Native buffer calls are
unchanged.

All six QEMU targets verify that an oversized send or a negative timeout
below the sentinel is rejected, and that rejected receives preserve the
output length and data. A subsequent valid receive still gets the
original message. The tests also cover IDs that would alias a valid
buffer after narrowing. Remaining items include valid variable-length
messages, exact nanosecond timeouts and deadline overflow, and
would-block eligibility and return-code mapping.

### Variable-length APEX buffer messages

CREATE_BUFFER now reserves fixed-size payload slots and records each
occupied slot's actual length separately. A short message still uses
one slot; SEND_BUFFER and RECEIVE_BUFFER preserve FIFO order, and
RECEIVE_BUFFER writes only that message's bytes and actual length
(Part 1-5 §§3.7.2.1.2–3.7.2.1.3). The 1 KiB payload budget is
unchanged; APEX-enabled buffer builds reserve another 2 KiB for
lengths. The APEX allocation check includes the aggregate payload
budget and does not precede duplicate detection. Native-created
buffers keep their legacy storage model.

All six QEMU targets verify mixed lengths, full message count,
wraparound, and preservation of destination bytes beyond LENGTH.
STM32L475 and both Pico 2 modes also verify a short message through
the blocking, suspension, and cancellation receive fixtures. The
existing x86 native middleware smoke test passes. Timeout precision
and blocking eligibility remain separate audit items.

### Buffer timeout width and overflow

The APEX send and receive paths pass full nanoseconds to the blocking
backends. The generic event backend checks a finite timeout before
touching queue state, even for an immediately satisfiable call; the
semaphore backend checks it before acquiring a slot or message count.
An overflowing timeout returns INVALID_PARAM and leaves receive output
arguments untouched. Native middleware still takes microseconds.
A backend would-block mode error now maps to INVALID_MODE.

All six QEMU targets verify overflow before an immediate send or
receive and a blocked receive with a finite timeout above the old
32-bit microsecond limit. The tests wake, resume, or cancel that wait
rather than waiting for its deadline. Existing finite-timeout and sender
controls also pass, as does the x86 native middleware smoke test.
Single-thread polling still supports only zero timeouts. Delayed-dispatch
deadline coverage remains open.

### Buffer calls from an error handler

Part 1-5 §§3.7.2.1.2–3.7.2.1.3 distinguish immediate operations
from calls that would block. The shared handler fixture assertions
verify NOT_AVAILABLE for empty receive and full send polls,
INVALID_MODE when a finite timeout would require blocking, and
NO_ERROR when a finite-timeout send or receive can complete
immediately. A rejected receive sets LENGTH to zero without writing
the message area, and a rejected full send does not replace the
queued message. These assertions pass in real APEX error handlers on
all six QEMU targets with the existing recovery transcripts unchanged.
The ceiling-mutex caller needs separate direct coverage.

### Buffer calls while holding a ceiling mutex

The ceiling-mutex fixture now runs the same buffer eligibility checks
while its periodic worker owns a tracked mutex. x86, PReP, and LEON3
verify NOT_AVAILABLE for polls, INVALID_MODE when a timed send or
receive would block, and NO_ERROR for immediate timed transfers.
Both rejected operations preserve queued data. The original mutex
handoff and priority transcript still passes. STM32L475 and Pico 2
do not expose this ceiling-mutex fixture. No runtime change was needed.

### Generic buffer deadline across retries

The generic APEX buffer backend computes one checked absolute deadline
before entering its wait loop. Each send or receive retry passes that
same deadline to the event wait. A retry at or after the deadline
returns TIMED_OUT rather than starting a fresh relative timeout.
Native event waits, public WAIT_EVENT, and the semaphore-backed buffer
path retain their existing interfaces.

The x86, PReP, and LEON3 buffer fixture wakes a suspended sender, refills
the freed slot before resuming it, and verifies that the sender returns
TIMED_OUT by its original deadline without changing the queued data.
On those same targets, the receiver regression wakes a suspended
receiver, then consumes the message before resuming it. The receiver
waits again and returns TIMED_OUT by its original deadline, with zero
length and an untouched message area. These tests cover deadline
reuse for the current wake-and-retry backend; they do not establish
that overtaking is compliant. Message and slot reservations in the
generic backend remain open.

### Opt-in buffer message and slot reservations

The reference-target reservation fixture selects the existing
semaphore-backed `buffer_blocking` profile and reserves three lock
objects for the buffer. x86, PReP, and LEON3 verify that a later caller
cannot take a message or the slot already assigned to a suspended
receiver or sender. Both granted workers complete after RESUME even
though their original deadlines passed while suspended. The existing
event-backed retry fixture remains separate and passes unchanged.

This is an opt-in deployment, not a migration of legacy buffers.
The PReP and LEON3 CI jobs now run the reservation fixture with exact
transcript checks; both commands passed locally in the pinned image.
Broader deployment rollout remains open. See below for grant cancellation.

### STOP after a buffer grant

The reference reservation fixture checks STOP after a grant to a
suspended sender or receiver on every run. STM32L475 and both Pico 2
modes now run distinct post-grant STOP fixtures alongside the original
pre-grant cases; all twelve checks passed from fresh QEMU builds.
Both Pico CI jobs select the new fixtures explicitly. Before the fix, the
reference probes reproduced a slot and message count staying
unavailable after the workers became DORMANT. Buffer count waits
now retain the grant's lock object until the wait returns. STOP before
that return restores the count or hands it to the next eligible waiter.
Ordinary semaphore grants are unchanged.

The post-grant STOP probes now pass on all six QEMU targets. The
default cancellation and suspension controls pass as well. Cancellation
after the wait has returned but before the buffer copy finishes is
outside this fix and remains unverified. In the current semaphore
backend the count wait returns before copy-lock acquisition, and
the copy updates the ring before the opposite count is published.
Source review therefore identifies separate pre-mutation and
post-mutation windows. A cleanup rule must distinguish them rather
than returning the original count after the ring has already changed.

### STOP after buffer acquisition, before copy

On x86 QEMU, the opt-in option
`apex_buffer_stop_before_copy_probe=true` pauses a sender after it
acquires both its slot and the copy lock, but before touching the ring.
The controller observes the sender waiting at that point, stops it,
and confirms it is DORMANT and the ring is empty. The next send returns
NOT_AVAILABLE instead of succeeding. This confirms a post-wait cleanup
problem, but the public result alone cannot distinguish the leaked
slot count from the retained copy lock. The x86 legacy and reservation
fixtures pass with the probe disabled. No runtime fix is included;
other targets and cancellation after ring mutation remain unverified.

### STOP after publication, before copy-lock release

The independent option `apex_buffer_stop_after_publish_probe=true`
pauses a sender after it updates the ring and publishes the message
count, but before releasing the internal copy lock. On x86 QEMU,
STOP makes the sender DORMANT, yet the published message remains
inaccessible to a polling receiver. The pre-copy probe still
reproduces its distinct failure and both normal x86 fixtures pass.

Part 1-5 §3.3.2.9 does not permit rejecting STOP solely because
the target is in a buffer operation. Before mutation, cancellation
must return the original reservation; after publication, it must
preserve the message and release the internal lock without restoring
the consumed slot. The interval between mutation and publication
still needs separate coverage. No runtime fix is included.

### STOP after ring mutation, before publication

The opt-in `apex_buffer_stop_before_publish_probe=true` fixture
pauses a sender after writing the payload and advancing the ring,
but before publishing the message count. On x86 QEMU, STOP makes
the sender DORMANT and the next receive cannot retrieve that message.
Both normal x86 buffer fixtures pass with the probe disabled.
This uses a test-only pause; it does not measure how often the
window is reached under normal scheduling.

A complete implementation should make ring mutation and publication
non-interruptible with respect to peer STOP, or keep enough state to
finish or roll back the mutation consistently before releasing the
copy lock. Merely returning the reservation or releasing the copy
lock cannot restore the relationship between the ring and its counts
at every tested boundary. No runtime fix is included.

### Paired buffer publication and unlock

The single-core semaphore-backed APEX buffer path now publishes its
opposite count and releases the internal copy lock in one kernel
operation, before rescheduling. It checks both semaphore IDs before
applying either update. Native calls still use their old sequence;
multiprocessor builds retain sequential signaling and were not
verified for this change.

The after-publication probe now pauses immediately after the paired
operation, the first point at which the guest can be stopped after
publication. x86, PReP, and LEON3 in QEMU verify that the published
message remains available exactly once. STM32L475 and both Pico 2
modes passed the normal blocking transfer, post-grant STOP, and
semaphore controls. The period between wait return and the syscall,
including ring mutation before publication, remains open.

The reference reservation fixture also verifies that paired completion
rejects identical semaphore IDs, an out-of-range copy-lock ID, an
already unlocked copy semaphore, and a saturated publication count
without changing either count. Valid completion produces exactly one
token on each semaphore. All reference fixtures and legacy controls
passed in QEMU on x86, PReP, and LEON3. This verifies the completion
primitive, not cleanup of a stopped process before that primitive runs.

### CREATE_BUFFER in NORMAL mode

For a new configured buffer with available resources, CREATE_BUFFER
now preserves the allocator's INVALID_MODE result in NORMAL instead
of reporting INVALID_CONFIG (Part 1-5 §3.7.2.1.1). Shared fixture
checks reserve a second buffer slot, use otherwise valid arguments,
and verify that the rejected call leaves the output ID unchanged.
Both reference backends and the STM32L475 and Pico 2 blocking
fixtures passed: 18 focused QEMU checks across the six targets.
Native creation and the remaining STOP/transfer issue are unchanged.

### CREATE_BUFFER dimension limits versus storage

CREATE_BUFFER now returns INVALID_PARAM for nonpositive dimensions
or dimensions above POK's APEX system limits. Valid dimensions whose
product exceeds the buffer storage budget return INVALID_CONFIG, as
does a request that fits the total budget but not the remaining
partition allocation (Part 1-5 §3.7.2.1.1). Rejection leaves the
output ID unchanged; a subsequent valid creation still succeeds.
Both reference backends and the STM32L475/Pico blocking fixtures
verify the distinction and aggregate exhaustion. The board polling
fixture verifies the storage error. All 18 focused QEMU checks
passed across the six targets.

### Public buffer name lookup

GET_BUFFER_ID now uses the same created-only lookup across all APEX
buffer profiles (Part 1-5 §3.7.2.1.4). A configured but uncreated
name or an unknown name returns INVALID_CONFIG and leaves the output
ID unchanged. A created buffer returns its public ID. Native lookup
keeps its existing behavior. Both reference backends and the board
polling fixtures passed the lookup assertions; the board blocking
fixtures passed as controls. All 12 focused QEMU checks passed.
GET_BUFFER_STATUS and STOP before transfer completion are separate
open items.

### Public buffer status: occupancy and dimensions

GET_BUFFER_STATUS now reports message occupancy and configured
dimensions in all APEX buffer profiles, including the legacy
event-backed profile (Part 1-5 §3.7.2.1.5). APEX-created buffers
track messages independently of payload length. Uncreated IDs
return INVALID_PARAM without changing the output record.
The reference fixtures verify empty, full, and wrapped queues
containing mixed-length messages; the board polling and blocking
fixtures also exercise occupancy. All 15 focused QEMU checks
passed across the six targets.

Waiter reporting is covered separately below. STOP before transfer
completion remains open.

### Public buffer status: waiting processes

Blocking APEX buffer status now reads the kernel wait queues instead
of returning zero unconditionally. The event-backed profile queries
its event queue; the semaphore-backed profile sums the item, slot,
and copy-lock queues. The kernel query validates ownership and excludes
expired queue entries. A process whose grant was already issued is
no longer queued. Single-thread polling still reports zero.

All 15 focused QEMU checks passed across the six targets. The
regressions verify a queued receiver is counted and a stopped or
granted receiver is not. Semaphore queues are sampled separately,
not as a single atomic snapshot. This does not change STOP cleanup.

### Buffer sender waiter counts

An infinite sender wait following a finite timeout was omitted from
status on STM32L475 and both Pico 2 modes: the queue query looked at
the stale scheduler wake-up time from the previous call. For a live
APEX queue entry, it now uses that wait's own deadline, where zero
means infinite. The sender fixtures verify a blocked sender is
counted, remains counted while suspended without a grant, and is
excluded after STOP or after receiving a grant. All 21 focused QEMU
checks passed across the six targets. Copy-lock and expired-entry
coverage remain open.

### Expired buffer sender status

On x86, PReP, and LEON3 in QEMU, both buffer backends count a
suspended sender until its finite deadline, then exclude it before
RESUME. The worker returns TIMED_OUT only after RESUME and leaves
the queued messages unchanged. All six reference checks passed.
Direct expiry coverage on STM32L475 and Pico 2, and copy-lock
waiter coverage, remain open. No runtime change was needed.

The STM32L475 and Pico 2 sender-suspension fixtures now exercise the
same deadline distinction before their existing grant-and-resume
case. They count a suspended finite sender before the deadline,
exclude it afterward while it remains suspended, and verify
TIMED_OUT after RESUME. The subsequent infinite wait and FIFO
delivery still pass. All 12 focused board-emulator checks passed;
expiry is now directly covered on all six QEMU targets. Copy-lock
waiter coverage and STOP before transfer completion remain open.

### Buffer status above 255 messages

The internal APEX buffer occupancy counter and the status capacity
and occupancy fields no longer truncate counts to eight bits.
The shared fixture creates a 512-slot buffer, fills it, checks both
reported counts, verifies another send returns NOT_AVAILABLE, and
drains it in FIFO order. It passes on both reference backends and
the STM32L475 and Pico 2 polling profile. All 15 focused QEMU
checks passed across the six targets.

### Buffer copy-lock waiter status

The opt-in `apex_buffer_copy_waiter_probe=true` fixture pauses one
sender while it holds the copy lock. A second sender with a free slot
available then blocks on that lock. Status reports zero before the
second sender queues, one while it waits, and zero after both sends
complete; both messages are received exactly once. The probe passes
on x86, PReP, and LEON3 in QEMU. The three board targets still lack
direct copy-lock contention coverage. This is a test-only hook and
does not change normal runtime behavior or STOP cleanup.

The separate four-thread STM32L475 and Pico 2 copy-waiter fixture
now verifies the same 0 → 1 → 0 count and checks both messages
arrive in FIFO order, exactly once. All nine focused board-emulator
checks passed, including the unchanged full-send and suspension
controls. Copy-lock waiter status now has direct QEMU coverage
on all six targets. STOP before transfer completion remains open.

### Public blackboard ID bounds

DISPLAY_BLACKBOARD, READ_BLACKBOARD, CLEAR_BLACKBOARD and
GET_BLACKBOARD_STATUS now check the full APEX ID before converting to
the native ID. Invalid IDs return INVALID_PARAM without changing the
valid board or the read/status outputs. The reference regression uses
an invalid ID with the same low byte as a created board. All 15
focused QEMU checks passed across the six targets. Waiter counts are tracked separately under public blackboard status.

### Blackboard creation size and storage

Under Part 1-5 §3.7.2.2.1, CREATE_BLACKBOARD now rejects zero and
negative sizes with INVALID_PARAM. A positive size that cannot fit
the remaining backing storage returns INVALID_CONFIG on all APEX
profiles, including the legacy reference backend. Native creation
behavior is unchanged. The six target fixtures verify zero, negative,
and above-total-budget requests leave the output ID unchanged and
allow valid creation afterward. All 15 focused QEMU checks passed.
The follow-up verifies exhaustion of only the remaining storage:
after creating a four-byte board, a 1,021-byte request returns
INVALID_CONFIG and leaves the spare slot and output ID unchanged.
Creating a new board in NORMAL with a free configured slot now
preserves the allocator's INVALID_MODE and leaves the output ID
unchanged. All 15 focused QEMU checks passed across the six targets
with the original transcripts.

### Public blackboard name lookup

GET_BLACKBOARD_ID uses a created-only lookup across APEX profiles
(Part 1-5 §3.7.2.2.5). Unknown and configured-but-uncreated names
return INVALID_CONFIG without changing the output ID; a created name
returns NO_ERROR and its assigned ID. The legacy APEX stub is
replaced without changing native lookup semantics. All 15 focused
QEMU checks passed across the six targets with existing transcripts.

### Public blackboard clearing

CLEAR_BLACKBOARD no longer returns a stub result on the legacy
backend (Part 1-5 §3.7.2.2.4). It clears under the existing message
lock without broadcasting to readers. Native clear is unchanged.
The reference lifecycle checks verify clearing a populated board
makes a subsequent poll return NOT_AVAILABLE. The polling board
fixtures retain their existing populated-clear checks. The blocking
fixtures on all six targets verify that clearing an empty board
leaves a reader WAITING and that an uncreated ID is rejected.
All 15 focused QEMU checks passed with the existing transcripts.

### Public blackboard status

GET_BLACKBOARD_STATUS reports the empty indicator and configured
maximum message size for created boards on every APEX backend
(Part 1-5 §3.7.2.2.6). An uncreated ID returns INVALID_PARAM without
changing the output record. Native status behavior is unchanged.
All 15 focused QEMU checks passed across the six targets: the
reference fixture verifies occupied and cleared status, the board
polling fixtures verify both states, and the board blocking fixture
verifies initial empty status and rejection of an uncreated ID.
WAITING_PROCESSES still needs a real count for blocking profiles;
the reference and small-board event paths track waits separately.

Blackboard status now reports queued readers through the reference
lock-object query and the small-board event wait state. Polling
profiles report zero. The count excludes a granted or expired event
wait and does not include internal copy-lock contention. All 18
focused QEMU checks passed, including three event lifecycle controls.
The six targets verified that a queued reader is counted and drops
out after STOP or a display grant.

The six blocking target fixtures now also verify that a suspended
reader counts before its finite deadline, stops counting once it
expires, and returns TIMED_OUT only after RESUME without modifying
the message area. All 15 focused QEMU checks passed with the
existing transcripts. Copy-lock contention is still not covered.

### Blackboard read length on empty and expired reads

READ_BLACKBOARD sets LENGTH to zero on NOT_AVAILABLE from an empty
poll and on TIMED_OUT, as required by Part 1-5 §3.7.2.2.3. Neither
path writes to the message area; invalid parameter handling and
native reads are unchanged. All 15 focused QEMU checks passed across
the six targets with existing transcripts. Would-block eligibility,
full-width deadlines, actual lengths on legacy successful reads,
and preserving a granted read through CLEAR remain separate.

### Blackboard display and successful read lengths

DISPLAY_BLACKBOARD rejects zero, negative, and oversized messages with
INVALID_PARAM (Part 1-5 §3.7.2.2.2). The legacy backend records the
actual displayed length under its message lock and READ_BLACKBOARD
uses it for APEX reads (§3.7.2.2.3). Native reads retain their previous
length behavior. A shared regression on all six QEMU targets verifies
that an accepted short message survives three invalid displays,
returns the actual length, and leaves the remaining destination bytes
untouched. All 15 focused checks passed with the existing transcripts.

### Blackboard read caller eligibility

READ_BLACKBOARD preserves INVALID_MODE and sets LENGTH to zero when
the underlying wait rejects an ineligible caller (§3.7.2.2.3).
The legacy APEX path uses one checked kernel deadline instead of
requiring a guest clock; the native read path is unchanged. The
x86, PReP, and LEON3 handler fixtures directly verify the empty poll,
rejected blocking read, and immediate timed read from an occupied
board. Their three lifecycle controls and all 12 small-board
blackboard controls passed. Direct small-board handler coverage
needs a smaller fixture: an extra board exceeds the current
handler deployment's fixed data region. Ceiling-mutex coverage,
full-width deadlines, and reads granted before a clear remain open.

The ceiling-mutex fixture now also verifies the three blackboard
read outcomes while holding a tracked mutex: empty poll, rejected
blocking read with zero length and untouched message, and immediate
timed read from an occupied board. x86, PReP, and LEON3 passed
with unchanged handoff transcripts. The first PReP boot failed the
older buffer assertion before reaching the blackboard check; this
did not recur on an unchanged rerun. No runtime code changed.

### Full-width blackboard read timeouts

Blocking APEX READ_BLACKBOARD now passes finite timeouts in 64-bit
nanoseconds. The reference path uses one checked absolute kernel
deadline; the small-board path computes remaining nanoseconds from
one start time for both lock and event waits. An overflowing timeout
is rejected before copying an available message. Native reads retain
their microsecond API and polling-only profiles retain their
zero-timeout restriction. All six QEMU targets verified a wait above
the old 32-bit microsecond limit that completed on display, and
rejected an overflowing timeout on an occupied board without
changing the read outputs. All 15 focused checks passed.

The follow-up verifies overflow on an empty board while a reader is
already queued. The rejected call returns INVALID_PARAM without
writing the length or message area and leaves the board empty with
the original reader still queued. All 15 focused QEMU checks passed
across the six targets with existing transcripts. Exact
sub-microsecond deadline measurement remains unverified.

### Blackboard display grants survive clear

Under Part 1-5 §3.7.2.2.3, a successful display grant lets the
already-waiting APEX reader copy the last displayed message even
if CLEAR_BLACKBOARD runs before the reader resumes. CLEAR still
makes the board empty for fresh callers, and receiving the grant
does not republish the message. Native reads are unchanged.
All six QEMU targets verify display, clear, fresh empty poll and
resume of the granted reader; all 15 focused checks passed with the
original transcripts. Expiry between grant and copy-lock acquisition
and multiple competing grants were not separately exercised.

The follow-up verifies finite grant timing on all six QEMU targets.
The reader is queued before display, stays suspended after its
100 ms wait deadline, then successfully receives the cleared
message on RESUME. The observer waits 120 ms after clear, and fresh
polls still see an empty board. All 15 checks passed with the
original transcripts; no runtime behavior changed. This does not
exercise copy-lock contention or multiple outstanding grants.

The reference lifecycle fixture now verifies two outstanding grants
from one display. Both readers reach WAITING and are suspended;
display removes both from the waiter count, clear hides the message
from a fresh poll, and each reader receives the payload only after
its own RESUME. x86, PReP, and LEON3 passed this direct check; all
12 unchanged small-board controls also passed.

The STM32L475 and Pico 2 suspend fixtures now also verify two
readers on one board. A single display grants both reads, clear
hides the message from fresh readers, and each suspended reader
receives the payload only after its own RESUME, after the original
deadline. The fixtures use four configured threads within the
existing 8 KiB stack reservation. All 15 focused QEMU checks passed
across the six targets with existing transcripts. No runtime code
changed.

The smaller numeric-recovery fixture directly verifies blackboard
eligibility in the STM32L475 and both Pico 2 error handlers. Empty
polls return NOT_AVAILABLE; blocking reads return INVALID_MODE with
zero length and unchanged data; timed reads from an occupied board
succeed immediately. The fixture checks PARTITION_RESTART after an
explicit WARM_START request, matching the restart-cause fix; the
automatic cold-recovery check is unchanged. All nine QEMU checks
passed, including the unchanged application-error handler and warm
restart controls. No runtime code or transcript verifiers changed.

### Blackboard copy-lock waiters

The small-board blocking fixture reproduced a missing waiter on
STM32L475 and both Pico 2 modes: a reader of an occupied board was
WAITING only on the copy lock, but status reported zero. APEX
status now includes queued copy-lock waiters as well as queued
event readers. The regression observes zero, one, then zero
waiters and verifies that the reader gets the stored message after
unlock. The two queues are sampled separately, not atomically.
Native status and the reference backend are unchanged. All 15
focused QEMU checks passed with the existing transcripts.

The small-board waiter total now comes from one checked kernel
query and one clock sample. It counts each thread at most once
across the display and copy-lock queues, excluding expired and
granted waits. The guest still reads the empty indicator and
configured size separately. Existing display, copy-lock, expiry,
STOP, grant and polling regressions passed: 15 focused QEMU
checks across all six targets. Mixed simultaneous waiters were
not tested directly.

The mixed-queue regression on STM32L475 and both Pico 2 modes
parks one reader in the display wait and a second behind the copy
lock. Status reports two; stopping the display waiter leaves one,
and stopping the copy-lock waiter leaves zero while the board
remains empty. All 15 focused QEMU checks across the six targets
passed with the existing transcripts. No runtime code changed.

### STOP while waiting for the buffer copy lock

The opt-in `apex_buffer_stop_while_copy_waiting_probe=true` fixture
reproduces a separate reservation leak on x86 QEMU. The first
sender holds the copy lock. The second reserves the last slot and
blocks on that lock. STOP makes the second sender DORMANT and
removes its lock wait, but after the first sender publishes, a new
send still returns NOT_AVAILABLE. This isolates a leaked slot from
the earlier probe where the stopped sender also held the copy lock.
Both x86 buffer controls passed with the probe disabled. No runtime
fix is included. Cleanup must retain the first reservation while
the thread waits on its second resource, then handle the mutation
and publication boundary separately.

The single-core timed and infinite APEX count waits now retain the
first reservation in kernel bookkeeping. STOP that cancels a
queued copy-lock wait returns that reservation without releasing
the other worker's copy lock. The initial granted-wait path still
returns its count exactly once. Normal completion and rollback clear
the bookkeeping; stopping a thread clears stale bookkeeping before
reuse. The probe passed on x86, PReP, and LEON3; all 24 focused QEMU
checks passed including the small-board cancellation and semaphore
controls. Direct small-board coverage of the two-resource STOP case,
polling acquisition, and cancellation after copy-lock acquisition
remain separate; this change does not roll back ring mutation.

The STM32L475 and Pico 2 copy-lock fixtures now exercise the same
two-resource STOP case directly. They preserve the normal two-send
handoff as a control, then stop the contender before it obtains
the copy lock. The stopped contender stays dormant, the holder
publishes, and a fresh send uses the recovered slot. The two
messages drain in order with no duplicate. All 18 focused
small-board QEMU checks passed with the existing transcripts.
No runtime code changed.

### STOP after copy-lock acquisition, before buffer mutation

For timed and infinite single-core APEX semaphore-backed buffer
calls, the kernel tracks the copy lock while the ring is untouched.
A private begin-copy operation ends this rollback-safe phase
immediately before send or receive touches the ring. STOP in the
pre-copy phase returns both the reservation and the copy lock
without publishing a transfer. The direct sender probe passed on
x86, PReP, and LEON3; all 27 focused QEMU checks passed across six
targets. Native and polling acquisition paths are unchanged.
Direct pre-copy receiver and small-board coverage, and cancellation
from the begin-copy boundary through publication, remain open.

The opt-in pre-copy probe now also stops a receiver while it owns a
message reservation and the copy lock, before copying or advancing
the ring. The receiver becomes DORMANT without returning; fresh
receives drain both original messages in FIFO order with no duplicate.
The sender and receiver probes and six normal buffer controls passed
on x86, PReP, and LEON3 (nine QEMU checks). No production behavior
changed. Direct small-board pre-copy coverage remains open.

The STM32L475 and both Pico 2 copy-lock fixtures now verify STOP
after acquisition and before copying for both send and receive.
The sender publishes nothing and both slots remain usable. The
stopped receiver leaves both original messages in FIFO order with
no duplicate. All 18 focused small-board QEMU checks passed with
the existing transcripts. Together with the reference probes,
this gives direct coverage on all six targets. The hooks are
fixture-only; polling acquisition and STOP during mutation remain
separate.

### Polling buffer acquisition before copy

Zero-timeout APEX calls on the semaphore-backed buffer now use a
nonblocking count acquisition that records successful reservations.
An unavailable count still returns immediately without enqueuing the
caller. After both acquisitions, the same begin-copy boundary as
for timed calls lets single-core STOP return both resources before
mutation. STM32L475 and both Pico 2 modes directly verified polling
sender and receiver cancellation, alongside the timed cases. The
six reference lifecycle controls and 33 small-board controls passed
(39 QEMU checks total). Native and dedicated single-thread polling
paths are unchanged. Cancellation during ring mutation or publication
remains open.

### STOP between buffer count and copy-lock acquisition

STOP now returns the first reservation even if the worker has not
yet called the copy-lock acquisition. It releases the copy lock
only if the worker owns it. The begin-copy operation clears both
rollback-safe pointers, so STOP after mutation starts cannot
mistakenly restore the original count. STM32L475 and both Pico 2
modes directly verified timed and polling sends and receives in
the count-only window, with the original pre-copy cases retained.
All 42 focused QEMU checks passed across the six targets.
Cancellation during mutation or publication remains open.

### STOP after a buffer update is staged for publication

After a single-core APEX semaphore-backed send or receive finishes
updating the ring, it records the count to publish and the copy lock
to release. STOP from that point completes both operations without
returning the consumed reservation. The sender probe passed on x86,
PReP and LEON3, with exactly one delivered message. All 42 focused
QEMU checks passed across six targets, including the 33 small-board
controls. Direct staged receiver and small-board STOP probes are
still open. An interruption during mutation, or between the ring
update and its staging syscall, is not covered by this recovery;
the transfer is not yet atomic across that interval.

The opt-in staged-publication probe now covers receive on x86,
PReP and LEON3 as well as send. A stopped receiver does not return;
its completed dequeue publishes exactly one free slot. A fresh
send fills that slot, another send finds the buffer full, and the
surviving and replacement messages drain in FIFO order. All nine
reference QEMU checks passed with the existing transcripts.
Direct small-board staged publication and interruption before
staging remain open.

STM32L475 and both Pico 2 modes now also directly exercise STOP
after staged publication for send and receive. The stopped sender
publishes one message; the stopped receiver frees exactly one slot
and the surviving and replacement messages drain in order. All 18
focused small-board QEMU checks passed with the existing transcripts.
The staging probes now cover all six targets. Interruption before
staging remains unresolved.

### Buffer ring state for rollback

The mutable buffer cursors, occupancy flags and message count now
live in one fixed-width ring-state record, separate from payload
storage and synchronization IDs. All 39 focused QEMU checks passed
across the six targets with existing transcripts. This refactor
does not change cancellation behavior. A subsequent rollback path
must validate the partition-local address, save the old record
before entering mutation, restore it before returning the original
count and unlocking, and retire the snapshot once publication
is staged. A partially written send slot is not visible after
metadata rollback; a receive does not modify queued payload bytes.
The interrupted caller's destination memory is not part of that
ring-state record.

### STOP rollback before buffer publication is staged

For single-core semaphore-backed APEX buffers, begin-copy validates
the partition-local ring address and saves its metadata. STOP before
staging restores that snapshot before returning the original count
and releasing the copy lock. Once publication is staged, STOP instead
finishes the transfer as before. Rollback restores queue state, not
the stopped receiver's destination memory; bytes in an unpublished
send slot remain inaccessible.

STM32L475 and both Pico 2 modes directly verified STOP after ring
mutation but before staging for timed and polling sends and receives.
The reference ports passed the staged send/receive probes and normal
buffer controls. All 42 focused QEMU checks passed across six targets.
The opt-in `-Dapex_buffer_stop_before_staging_probe=true` variant of
`arinc653_buffer_reservations` now directly verifies the same timed and
zero-timeout send and receive rollback on x86, PReP, and LEON3. A stopped
sender publishes nothing and leaves both slots usable; a stopped receiver
leaves both original frames queued in FIFO order. Each target also passed
the staged-publication probe and both normal buffer controls, for 12
reference QEMU checks with unchanged transcript expectations.

### Framed queue timeout bounds

Part 1-5 §§3.6.2.2.2–3.6.2.2.3 require INVALID_PARAM for an
out-of-range timeout, including overflow in the clock calculation.
Both framed backends now check finite deadlines against the signed
APEX clock range before accessing the queue, even when the operation
could complete immediately. The reference framed wait uses the checked
absolute deadline within the syscall; native byte-queue waits retain
their relative timeout path.

The shared fixture checks overflow on a full and a non-full source
and on an empty and a populated destination. Rejection preserves
queue status, FIFO delivery, and receive outputs. These checks passed
on all six targets, as did the small-board deadline and sender-suspend
controls and the x86 native queue control (13 passing checks total).
PReP's first run reported a source-status assertion failure; the
unchanged rerun matched the original transcript.

The shared framed baseline and sender-order fixture also verify a finite
timeout of 4,294,967,296,001 ns (above the 32-bit microsecond limit, with
only 1 ns in the low 32 bits). Both calls are observed queued before a
frame or slot becomes available and then complete normally. This checks
acceptance, blocking, and delivery, not expiry after the full duration.
The short-expiry and suspended-deadline controls remain unchanged. All
18 focused checks passed across the six targets; PReP first reported
queue-status failures in the baseline fixture, then matched both exact
transcripts on an unchanged rerun.

### Framed queue waiter count after grant

The direct FIFO no longer counts an assigned send or receive as a queued
waiter while its syscall is pending. This matches the reference backend,
which removes the waiter when assigning a grant. Reservation and completion
behavior are unchanged. The shared clear/STOP fixtures verify that an
assigned receive stops counting before its owner runs, including after a
clear. All 15 focused QEMU checks passed across the six targets, including
the small-board deadline controls. Expired waits without a grant still need
dedicated status coverage on both backends.

### Framed queue waiter count at expiry

Both backends exclude expired, ungranted waits from WAITING_PROCESSES
without removing the underlying wait record. A suspended receiver counts
before its deadline and stops counting afterward, before RESUME. Once
resumed it returns TIMED_OUT with zero length and no data copy, then can
receive the ordinary queued traffic. STM32L475 reproduced the stale count
before the fix. All six targets passed the suspended-receiver regression;
the small-board clear/grant and periodic-peer controls also passed (12
focused checks). Sender expiry uses the same accounting but was not
exercised directly.

The sender-suspend fixture now directly verifies the same expiry boundary
on all six targets. A full source retains both frames while the sender is
suspended; after its deadline the waiter count is zero, and only RESUME
lets the call return TIMED_OUT. A subsequent wait can still be suspended,
resumed and stopped. The reference fixture leaves a wider margin before
the scheduler's queue flush; PReP and LEON3 use a larger sender test
partition for the archived ELF. All nine focused checks passed, including
the small-board sender STOP controls.

### Framed receive grant held past its deadline

The shared clear-with-grant fixture now suspends a finite-timeout
receiver before the source publishes. The observer verifies that the
frame is assigned before the deadline, clears the destination, and
waits until after the original deadline before resuming the receiver.
The assigned receiver still gets the original frame exactly once;
unassigned frames are discarded and the retained grant is not
available to a fresh poll. All 15 focused QEMU checks passed across
the six targets, including the STOP and small-board deadline controls.
Sender grants held past their deadlines were not exercised.

### Framed send grant held past its deadline

With `-Dapex_framed_sender_grant_deadline_probe=true`, the FIFO sender
order fixture suspends a finite-timeout sender while the source is full.
A slot becomes available before the deadline, but a competing poll cannot
take it either before or after expiry. RESUME lets the assigned send
complete successfully after its original deadline, and the destination
receives exactly the expected four frames in FIFO order. This opt-in
case and the unchanged default sender-order case passed on all six QEMU
targets (12 checks). No production behavior changed.

### Process-name lookup on failure

GET_PROCESS_ID now leaves the caller's output ID unchanged when no
process has the requested name, as in the error branch of Part 1-5
§3.3.2.1. The process fixtures verify this before creation and for an
unknown name after creation; a created name still resolves normally.
All nine focused QEMU checks passed across the six targets. PReP's
first run passed the lookup assertions but failed a later periodic
release check; the unchanged rerun matched the expected transcript.

### Reservation-profile rollout

The reference ceiling-mutex fixture now uses the semaphore-backed
buffer profile. Its buffer eligibility and mutex handoff assertions
passed on x86, PReP and LEON3. PReP's first run passed the buffer
assertion but failed the later blackboard check; an unchanged rerun
matched the expected transcript.

The reference error-handler fixtures remain on the event-backed profile.
In the migration trial, finite semaphore-backed waits needed the kernel
GETTICK syscall. Enabling it made the recovery fixture pass on x86 and
LEON3, but PReP still failed its blackboard assertion. Restoring the
original recovery deployment made all three recovery controls pass.
This is a fixture migration, not a change to the default legacy buffer
backend or a resolution of its overtaking behavior.

### Recovery buffer rollout and blackboard timeout precedence

On PReP, three of four instrumented recovery boots with reservation-backed
buffers returned TIMED_OUT instead of INVALID_MODE on an empty blackboard
read by the error handler. The absolute event wait checked elapsed time
before checking whether the caller could block. After validating the
deadline's range, it now checks caller eligibility before expiry, as
required for the would-block branch of Part 1-5 §3.7.2.3. Polls,
immediate reads, and native waits are unchanged.

The reference recovery fixtures now use reservation-backed buffers
with GETTICK enabled for their finite waits. All 12 recovery, mutex,
reservation, and legacy-buffer checks passed on x86, PReP, and LEON3
with unchanged transcripts. Four additional PReP boots matched the
expected recovery transcript. The legacy event-backed buffer path is
still exercised separately; its overtaking behavior is not resolved.

### Generated single-core APEX buffer default

The YAML generator now selects reservation-backed buffers for single-core
partitions with `arinc653_buffer`, allocates three lock objects per buffer,
and enables GETTICK for finite waits. The kernel and guest headers use the
same profile selection. Explicit `buffer_blocking` still works. Native-only
and multicore deployments keep their prior default, and
`buffer_single_thread_poll` remains a separate profile. The legacy retry
fixture explicitly selects `buffer_legacy_event`; this compatibility path
still permits overtaking and is not evidence of reservation compliance.
Handwritten deployments are unchanged.

The generator rejects tables above the kernel's 255-lock-object limit.
Generator tests and a 255/258-object boundary check passed. The reference
reservation fixture now verifies the generated default without an explicit
blocking flag. All 21 QEMU checks passed across the six targets, covering
reservations, legacy retries, polling, mutex calls, and warm restart.

### Negative process timing attributes represent infinity

Part 1-5 §3.4.1 defines any negative duration as infinite, with -1 as
the canonical value. This supersedes the earlier CREATE_PROCESS audit
entry that treated values below -1 as invalid. The APEX wrapper now
normalizes negative PERIOD and TIME_CAPACITY before native thread
creation; it still rejects a finite capacity greater than a positive
finite period. Native thread callers and other APEX timeout services
are unchanged by this patch.

All six target fixtures created and ran an aperiodic process with
PERIOD = -2 and TIME_CAPACITY = -3, verified canonical infinite status
and an infinite deadline, and passed the remaining process controls
(12 QEMU checks). Other APEX APIs that interpret infinity still need
review against their service-specific rules.

### Negative infinite event and semaphore waits

Part 1-5 §3.4.1 treats any negative duration as infinite, and
§§3.7.3.2 and 3.7.4.4 allow infinite waits. WAIT_EVENT and
WAIT_SEMAPHORE now pass every negative value to the existing
infinite-wait path. Zero remains a poll, and finite deadline overflow
is still rejected. This supersedes the earlier semaphore rule that
rejected values below -1.

All six targets verified that -2 blocks and completes on SET_EVENT
or SIGNAL_SEMAPHORE. All 15 focused QEMU checks passed, including
the existing finite timeout and cancellation controls. Native wait
interfaces are unchanged.

### Negative infinite buffer, blackboard, and queuing waits

The APEX buffer send/receive, blackboard read, and queuing-port
send/receive wrappers now map every negative timeout to the existing
infinite-wait sentinel, as specified in Part 1-5 §3.4.1. Zero remains
a poll, finite deadline validation is unchanged, and native callers
retain their original interfaces. This supersedes the older buffer
test that rejected values below -1.

All six targets exercised -2 in the blackboard and framed send/receive
fixtures. The reference buffer fixtures exercised -2 for immediately
available sends and receives, including the legacy and reservation
profiles; the small-board buffer fixtures exercised it in blocking send
and receive paths. All 24 focused QEMU checks passed with the existing
transcript verifiers. The x86 local blackboard smoke test also covers
an empty read that times out, followed by a read with -2 that returns
the next displayed value and its length. Its expected transcript is
unchanged.

### SET_PRIORITY while holding a ceiling mutex

For single-core reference targets, the APEX priority service now saves
the new retained priority on the outermost held ceiling mutex instead
of rejecting the call. The effective priority remains boosted through
nested locks, and the final unlock restores the new retained priority.
Native priority changes and small-board dispatch are unchanged.

The mutex fixture exercises the APEX syscall with two held locks and
checks the effective priority after each unlock. All nine focused QEMU
checks passed across the six targets, including the public process
priority controls. This does not verify same-priority ready-queue
ordering or multicore mutex behavior.

### SET_PRIORITY ready-queue order

Part 1-5 §3.3.2.4 requires a READY process to move to the back of
its priority queue, even when assigned the same numerical priority.
The APEX path now reapplies FIFO order on all six targets and requests
rescheduling only for runnable targets. The native priority service
is unchanged.

The process fixtures start two equal-priority peers, reapply the first
peer's priority, then verify the second runs first. All 12 focused
QEMU checks passed across the six targets, including ready-peer and
ceiling-mutex controls. Multicore mutex behavior remains unverified.

### Sampling write validation precedence

Part 1-5 §3.1 does not prescribe the order of error tests. POK now
rejects zero or negative write lengths at the common APEX boundary,
including on a destination port. A valid-length write to a destination
still returns INVALID_MODE. Native calls are unchanged.

The new assertions passed in QEMU on x86, PReP, LEON3 and both Pico 2
ports. The native x86 sampling control passed. The default generated
STM32L475 fixture failed on both the patch and its parent. The receiver
got a valid four-byte zero from the source-first sentinel write, returned
failure code 5, and hit the MPU on its way to the privileged idle fallback.
The generated AADL schedule runs the receiver before the sender, so the
sentinel is published after the destination opens.

An isolated STM32L475 run swapped only the two generated partition windows
to restore the intended source-first sequence. It passed the unchanged
verifier, covering the new write assertions as well as pre-creation empty
read, later delivery, and expiry. The checked-in AADL schedule remains
unchanged and the default fixture is still failing.

### Partition assigned-core count

GET_PARTITION_STATUS now includes the Part 1-5 NUM_ASSIGNED_CORES field.
The kernel counts the bits in the calling partition's configured affinity
mask, not the module's total cores. The C and Ada output records both
include the new field; callers built against the old record must rebuild.

Direct single-core assertions passed on x86, PReP, and LEON3 in the
partition fixture and on STM32L475 and both Pico 2 modes in the numeric
fixture. The Ada 95 i386 ABI probe verified the new field with a distinct
value. The opt-in x86 QEMU fixture `-Dapex_assigned_cores_probe=true`
also verifies that a partition assigned CPUs 0 and 2 reports two cores
in a four-CPU module. The single-core x86 control passed alongside it.
This checks the reported count, not general multicore APEX behavior.
The broader small-board scheduling fixtures did not pass the earlier batch;
their failures are separate from the direct core-count assertions.

### Repeated partition mode requests

Part 1-5 §3.2.2.2 specifies NO_ACTION when NORMAL is requested while
already in NORMAL. The public wrapper no longer short-circuits other
implemented same-mode requests. In particular a WARM_START request
during warm initialization now reaches the kernel's existing restart
checks. POK's configured handler-only restart policy is unchanged;
an initializer receives INVALID_MODE rather than a misleading NO_ACTION.
Explicit COLD_START is covered in the following section.

The reference partition fixtures and the three small-board warm-restart
fixtures verify the rejection. The small-board fixtures first complete
the authorized handler restart. Existing transcripts were unchanged,
and the x86 sparse-affinity control also passed (seven QEMU checks total).

### Explicit cold partition restart

SET_PARTITION_MODE(COLD_START) now delegates to the kernel under the
same handler-only policy as WARM_START. The reference kernel already
had a cold restart path; Cortex-M and Hazard3 now track explicit
restart separately from the warm/cold selector so the next initializer
gets COLD_START with PARTITION_RESTART, not HM_PARTITION_RESTART.

The opt-in `-Dapex_cold_restart_probe=true` numeric fixture passed
strict QEMU transcript checks on STM32L475 and both Pico 2 ports.
Their default warm variants also passed, as did the x86 partition and
error recovery controls. The same opt-in now exercises the reference
recovery fixture on x86, PReP, and LEON3. All three matched their cold
transcripts, including reinitialization in COLD_START with
PARTITION_RESTART and successful post-restart delivery. The default
warm transcripts are unchanged.

### IDLE partition mode

Part 1-5 §3.2.2.2 requires an IDLE request to shut down the calling
partition, not the module. Both syscall paths now set the partition
to IDLE and invoke the scheduler. Permissions for NORMAL and the
restart modes are unchanged.

The opt-in `-Dapex_idle_probe=true` fixture passed on all six targets
in QEMU. The initializer requests IDLE and never returns; a peer
partition then runs beyond a subsequent idle window. The x86 partition
mode control also passed. With `-Dapex_idle_worker_probe=true`, an
ordinary APEX worker first verifies NORMAL, then requests IDLE.
All six workers stopped without returning, and their peer ran beyond
a subsequent idle window. The x86 initializer control passed again
with its original transcript. This does not establish multicore IDLE
behavior.

On STM32L475 and both Pico 2 ports, the initializer variant now omits
APEX worker support entirely. IDLE is dispatched independently of that
feature; NORMAL and restart retain their existing checks. All three
partition-only runs and all three worker-enabled controls passed in QEMU
with the same peer-window assertions.

### APEX event status

GET_EVENT_STATUS now implements Part 1-5 §3.7.2.4.6. It reports the
event latch and queued waiters. The reference wrapper uses the event
lock and the existing kernel waiter query; the small-board path reads
both fields in one syscall. An invalid ID returns INVALID_PARAM
without modifying the status record.

The shared lifecycle fixture verified DOWN and UP, a queued waiter,
and exclusion of a granted suspended waiter and an expired waiter on
all six targets. The x86 standalone event control also passed. All
seven QEMU checks retained their original expected transcripts.

### Resetting an event while processes are waiting

The shared lifecycle fixture verifies Part 1-5 §3.7.2.4.3: RESET_EVENT
leaves an ungranted waiter queued and does not undo a grant already
issued to a suspended waiter. In the latter case the event reads DOWN
with zero queued waiters, and the granted process completes its
original wait after RESUME. All six QEMU targets matched their
existing transcripts. No runtime code changed.

### APEX semaphore status

GET_SEMAPHORE_STATUS implements Part 1-5 §3.7.2.3.5. Both dispatch
paths use the same locked snapshot of the current value, maximum
value, and waiting-process count. Invalid IDs return INVALID_PARAM
without modifying the status record.

The lifecycle fixtures on all six QEMU targets verified status with
an available token and with a queued process, plus output preservation
for an invalid ID. The expected transcripts are unchanged.

All six QEMU targets also verify that a suspended process with a
semaphore grant is no longer counted as queued and that its reserved
token is not counted as available. On x86, PReP, and LEON3 the fixture
checks that an expired suspended waiter is excluded before RESUME.
The existing lifecycle transcripts are unchanged.

STM32L475 and both Pico 2 ports now also verify expiry before RESUME.
The suspended waiter counts before its deadline, is excluded afterward
without returning or acquiring a token, and returns TIMED_OUT only after
RESUME. Both the lifecycle and STOP fixtures passed on all three ports;
their expected transcripts are unchanged.

The STOP fixtures verify that canceling a queued semaphore waiter
immediately removes it from WAITING_PROCESSES without creating an
available token. The check runs before any subsequent SIGNAL_SEMAPHORE.
All six targets passed, including the three small-board lifecycle
controls (nine QEMU checks). Expected transcripts are unchanged.

The lifecycle fixtures also verify Part 1-5 §3.7.2.3.3 at a positive
maximum: SIGNAL_SEMAPHORE returns NO_ACTION, and the next status
snapshot still reports one available token, a maximum of one, and
zero waiting processes. All six targets passed, including the three
small-board STOP controls (nine QEMU checks). No runtime code or
transcript expectations changed.

### Process status entry point and invalid ID

The process fixtures on all six QEMU targets verify that
GET_PROCESS_STATUS reports the entry point accepted by CREATE_PROCESS.
In the same running process, an invalid ID returns INVALID_PARAM and
preserves the checked status fields: process state, entry point and
deadline. All six expected transcripts are unchanged.

### Zero process period

CREATE_PROCESS rejects a zero period with INVALID_PARAM before
allocating a process, whether or not its deployment supplies an
explicit partition period. Zero cannot describe a recurring release
interval; negative periods still select the aperiodic profile, and
positive periods retain the existing configured-multiple check.
All six QEMU process fixtures verified rejection with the output ID
unchanged, then successfully created their valid processes.

### Consuming APEX error status

Part 1-5 §3.8.2.3 removes a reported error from the pending process
error list. GET_ERROR_STATUS now consumes POK's pending error on a
successful read. A second call by the handler returns NO_ACTION and
preserves the status record when no other error is pending. The native
getter still only observes the record.

The reference error fixture and the STM32L475 and Pico 2 handler and
warm-restart fixtures verify the second call and then check the original
error data. All 12 focused QEMU checks passed with the existing
transcripts. POK still stores a single pending record; FIFO ordering of
multiple errors and redispatch of the handler with a backlog are not
established by these tests.

### Application errors escalated to partition health monitoring

Part 1-5 §3.8.2.4 routes application errors raised by the error handler
itself, or raised when no process error handler exists, to higher-level
health monitoring. The shared kernel path now calls POK's partition
health-monitor hook in both cases without creating or replacing a
process error record. The small-board dispatch still requires the
existing APEX handler feature and preserves message validation.

A host unit test links the actual shared kernel path and verifies both
fallback cases and ordinary process-handler routing. Nine QEMU controls
on the six targets passed with their existing transcripts; those controls
exercise ordinary process-handler delivery and warm recovery, not
fallback recovery itself. The existing partition hook accepts the error
code but not the original message. Message delivery to higher-level
health monitoring, module-level policy dispatch, and end-to-end fallback
recovery remain open.

The opt-in `-Dapex_error_fallback_probe=true` fixture
(`arinc653_error_fallback`) verifies the callback from guest code on x86,
PReP and LEON3. The initializer raises an error before creating a process
handler. A worker then raises a normal process error, and the handler
raises a second application error itself. The test callback receives
`APPLICATION_ERROR` in both fallback cases. It returns without taking a
recovery action; the handler resumes and sees `NO_ACTION` rather than a
recursive process error. STM32L475 and both Pico 2 modes now run the
same guest and callback using the numeric-recovery deployment. All
nine focused board-emulator runs passed, including the unchanged
numeric and handler controls. The probe verifies callback routing on
all six targets, not a recovery action taken by the callback.

An initial x86 probe with the handler created before the reporter found
that the status call succeeded but did not report the expected APEX
process ID. In that layout the handler consumes a native thread slot but
not a public APEX process ID, and the wrapper copies the native partition
thread index directly. The fallback fixture allocates the reporter
first to isolate routing. Translation when native and public IDs differ
needs its own fix and regression.

### Failed process identity in APEX error status

GET_ERROR_STATUS translates the faulting native thread ID through the
same registry as GET_MY_ID when the partition has registered APEX
processes. An unregistered thread in such a partition has no public
process ID and is reported as zero. The native getter and legacy APEX
error-only deployments keep their partition-relative thread indices.

The reference fallback fixture and the STM32L475 and Pico 2 handler
fixtures now create the error handler before the reporter. This consumes
a native thread slot without consuming a public process ID. All six
targets verified that GET_ERROR_STATUS reports the ID returned by
CREATE_PROCESS. Ten focused QEMU checks passed, including the x86
legacy recovery control, with unchanged transcripts.

### Duplicate error handler creation in NORMAL

Part 1-5 §3.8.2.2 lists the already-created check before the operating-mode
check. CREATE_ERROR_HANDLER now returns NO_ACTION for a duplicate in
NORMAL, rather than INVALID_MODE. A worker in NORMAL requests a different
entry point, then raises an application error; the original handler
still receives it. Ten focused QEMU checks passed across all six targets
with the existing transcripts unchanged. Stack-size validation and
creation in NORMAL when no handler exists are separate audit cases.

### Error handler stack-size bounds

Part 1-5 §3.8.2.2 requires INVALID_CONFIG for a stack size outside the
supported range. Reference ports now check for zero and requests larger
than the fixed stack slot before allocating a handler. The small boards
retain their existing per-partition stack-size check. Duplicate
creation still takes precedence, and stack allocation is unchanged.

All six targets rejected zero and a 16 MiB request, subsequently created
a valid handler, and dispatched it. Ten focused QEMU checks passed with
unchanged transcripts. Creation in NORMAL with no existing handler
remains a separate audit case.

### New error handler creation in NORMAL

The opt-in `arinc653_error_create_normal` probe checks §3.8.2.2 with
a valid stack request, a free thread slot and no existing handler. An
ordinary process in NORMAL gets INVALID_MODE. A subsequent application
error reaches the partition health monitor with no process handler
installed, confirming that the rejected call did not create one.

The probe and the existing fallback control both passed on all six QEMU
targets (12 checks). No kernel or existing expected transcript changed.

### Application error input bounds

Part 1-5 §3.8.2.4 rejects a negative or oversized message length and
any code other than APPLICATION_ERROR. The shared NORMAL-mode probe
verifies INVALID_PARAM for all three cases and confirms that none
invokes partition health monitoring. A zero-length APPLICATION_ERROR
with a valid message address returns NO_ERROR and invokes the
partition hook exactly once. The existing fallback probe continues
to check delivery of a nonempty payload to a process error handler.

Ten focused QEMU checks passed across the six targets with existing
transcripts unchanged. No production code changed. This does not
test a null message address or message forwarding by the partition
health-monitor hook.

### APEX health-monitor message capacity

Part 1-5 Appendix B defines the C MAX_ERROR_MESSAGE_SIZE as 128. POK
previously exposed only 64 bytes despite its larger native error
record. The public C constant and ERROR_STATUS_TYPE now use 128 bytes;
the native record and the vendored Ada array are unchanged. Rebuild C
callers of GET_ERROR_STATUS because the public output record is larger.

All six QEMU targets accepted a 128-byte REPORT_APPLICATION_MESSAGE,
rejected negative and oversized report lengths, and delivered a
128-byte application error to the process handler with both endpoint
bytes intact. Fourteen focused QEMU checks passed, including existing
controls. The Ada 95 i386 ABI probe verified the final array element
across the C/Ada boundary; it did not test a 128-valued Ada LENGTH.
Report delivery still uses POK's plain-text console backend.

### Public error-status field order

Part 1-5 Appendix E orders the C fields as FAILED_ADDRESS,
FAILED_PROCESS_ID, ERROR_CODE, LENGTH, and MESSAGE. POK now uses that
order and no longer rewrites the vendored Ada record to match the
previous C layout. Native kernel error records are unchanged.

The i386 Ada 95 ABI probe checks the C offsets and reads all scalar
fields and both ends of the message array from Ada. Ten focused QEMU
checks passed across the six targets with existing transcripts.
Rebuild callers of GET_ERROR_STATUS and regenerate previously adapted
Ada bindings; the public field offsets changed.

### Error handler STOP_SELF after reading its error

Part 1-5 §3.8.2.2 specifies STOP_SELF to finish an error handler. The
STM32L475 and Pico 2 dispatchers now admit the configured handler while
preserving the ordinary worker and initializer eligibility checks.
The shared fallback fixture reads the error, checks that a subsequent
read finds no recursive error, and calls STOP_SELF. The reporter must
resume and the handler must not return from STOP_SELF.

Ten focused QEMU checks passed across the six targets, including the
ordinary worker STOP_SELF controls on the small boards. Dispatch in a
handler-only configuration still needs direct coverage. The next
section records the separate unread-error case.

### Error handler STOP_SELF with an unread error

Part 1-5 §3.8.2.3 treats handler completion without a GET_ERROR_STATUS
call as a partition-level ILLEGAL_REQUEST. For POK's configured
single-pending-error path, APEX STOP_SELF now clears the unread record
and calls the partition health-monitor hook. If the hook returns, the
handler stops and the reporting process can resume. Native STOP_SELF
is unchanged.

The opt-in `arinc653_error_unread` probe checks exactly one
ILLEGAL_REQUEST callback and verifies that the handler never returns
from STOP_SELF. Both it and the normal read-before-stop control passed
on all six targets. Sixteen focused QEMU checks passed, including the
existing worker and recovery controls. The callback in this fixture
returns rather than attempting recovery. Multiple queued errors and
redispatch after partial consumption remain separate cases.

### Sequential error-handler activation

A second application error must start a stopped handler at its entry
point rather than resume its previous STOP_SELF call. The strengthened
fallback probe reproduced the latter behavior on x86 before the fix.
Activation now rebuilds the stopped handler's saved initial context in
place, without allocating a new thread or resetting an active handler.

The reporter raises two sequential errors. The handler enters twice,
consumes both reports and stops after each one. The reporter resumes
after each completion. Sixteen focused QEMU checks passed across all
six targets, including the unread-error and existing recovery controls,
with unchanged transcripts. This does not test redispatch with multiple
errors already pending at STOP_SELF.

### Health-monitoring inventory scope

The post-baseline inventory links the health-monitoring evidence above
without changing the historical x86 fixture list. The public C
`CONFIGURE_ERROR_HANDLER` service (Part 1-5 §3.8.2.5) is absent.
Sequential handler entry and single-record consumption are verified;
they do not establish FIFO behavior for multiple pending errors,
redispatch with a backlog, or handler concurrency across cores.

### Partition health-monitor warm-restart action

The opt-in `arinc653_error_hm_restart` probe configures a test partition
health-monitor callback to take a warm-restart action on APPLICATION_ERROR
raised in NORMAL without a process error handler. On x86, PReP, and LEON3,
the old reporter never resumes and a fresh initializer verifies
WARM_START and HM_PARTITION_RESTART. The x86 returning-callback control
also passed. No production recovery policy was changed.

STM32L475 and both Pico 2 modes now run the same probe through their
deferred restart path. The kernel callback queues the restart and the
syscall dispatcher leaves the old reporter stopped. The fresh initializer
verifies the same warm mode and HM cause. All nine small-board checks
passed, including returning-callback and explicit warm-restart controls.

The opt-in `arinc653_error_hm_cold_restart` variant selects a cold
restart through the same callback. The old reporter never resumes and
the fresh initializer verifies COLD_START with HM_PARTITION_RESTART.
The cold and unchanged warm probes passed on all six QEMU targets
(12 checks). This verifies configured restart actions, not the default
policy or any additional cold-versus-warm memory semantics. Module-level
HM policy remains open.

### Application-error payload at the partition HM hook

The kernel now offers `pok_partition_application_error` to configured
partition health monitors. It passes a bounded, synchronous copy of the
application payload; an empty payload is represented by a null pointer
and zero length. The default implementation dispatches to the existing
code-only hook, so existing callbacks need not change. The new hook
must not retain the pointer.

The six-target probe checks a one-byte payload without a process error
handler, a binary payload with an embedded zero raised by the handler,
and an empty payload in the warm-restart case. Sixteen focused QEMU
checks passed with the existing transcripts. A host test verified the
default adapter still calls the code-only hook.

### Configured application-error routing to module HM

For higher-level application-error fallback, the kernel consults the
optional `pok_application_error_targets_module` policy hook. The
default selects partition HM; a module selection calls
`pok_module_application_error` instead, with the same synchronous
message snapshot. If not overridden, the module callback calls the
existing code-only kernel error hook. Process-handler delivery is
unchanged.

The opt-in module probe selects module HM for a NORMAL-mode application
error without a process handler. All six targets verify exactly one
module callback with the original binary payload and no partition
callback. The six default partition-route controls and the legacy-hook
host test also passed. This is a callback policy interface, not generated
Multi-Partition HM tables. The configured shutdown action is covered below.

The opt-in `arinc653_error_module_handler` variant selects module HM
only when the process handler raises the error. The initializer's
earlier error still goes to partition HM. Ordinary worker errors still
reach the process handler; its own binary application error reaches
only the module callback, exactly once. The handler then sees NO_ACTION
rather than a recursive process error and finishes. All twelve QEMU
checks passed across the six targets, including the default partition
route controls. No production code changed.

### Configured module HM shutdown action

The opt-in `arinc653_error_module_shutdown` probe configures the module
callback to validate the payload and take the port's shutdown action.
The reporter must not resume. QEMU exits cleanly on x86, STM32L475, and
both Pico 2 modes; PReP and LEON3 emit the action marker and halt in place
until their runner times out. Both the shutdown and returning-callback
probes passed on all six targets (12 checks). No production code changed.
This does not verify a module reset or generated health-monitor policy tables.

### YAML application-error fallback policy

A generated deployment can set `application_error_hm: module` on a
partition to route higher-level application-error fallback to module
health monitoring. The default (or explicit `partition`) selects
partition health monitoring. Other values are rejected. This setting
does not affect delivery to an existing process error handler. Custom
kernel policy overrides remain available.

Generator tests verify partition ordering, defaults, and invalid input.
A legacy kernel header was byte-for-byte unchanged. The module
fallback probe now uses the generated route table on all six targets,
without overriding the selector. Each generated kernel header contains
the module route and each probe receives the original message only at
the module callback. Sixteen QEMU checks passed, including unchanged
default partition-route controls and the x86 and small-board shutdown
controls. This field does not implement general Multi-Partition HM tables.

### Public process identity in initializer and handler contexts

Part 1-5 §3.3.2.14 requires INVALID_MODE from GET_MY_ID when the caller
has no process identifier. The shared error fixtures verify that both
the initializer and the process error handler receive INVALID_MODE
without changing the output ID. The ordinary reporting worker receives
the same public ID that CREATE_PROCESS returned, even though handler
registration reserved an earlier native thread slot.

The normal and unread-error probes passed on all six QEMU targets
(12 checks) with unchanged transcripts. No runtime change was needed.

### Error-status caller context and FAULTED representation

Part 1-5 §3.8.2.3 requires INVALID_CONFIG when GET_ERROR_STATUS is
called outside the process error handler. The initializer and ordinary
reporting worker now exercise that case and verify that the address,
process ID, error code, length, and message sentinel remain unchanged.
The normal and unread-error probes passed on all six QEMU targets
(12 checks), with unchanged transcripts.

The public C header now defines FAULTED = 4, matching Appendix E and
the Ada enumeration, without changing existing state values. This is
only the public representation. The configured numeric-error paths
still use the kernel's stopped state for the faulting worker. Reporting
FAULTED at runtime and making STOP, SUSPEND, RESUME and start operations
distinguish it from DORMANT remain open.

### Runtime FAULTED state for configured numeric errors

The configured numeric-error paths now put a faulting worker in a
non-runnable kernel FAULTED state before dispatching its process error
handler. The APEX status wrapper translates that state to public
FAULTED. SUSPEND rejects the state, START takes no action until it
becomes DORMANT, and STOP makes it DORMANT. The APEX RESUME paths accept
FAULTED without applying the ordinary periodic-process exclusion.

STM32L475 and both Pico 2 modes directly verified FAULTED, START and
SUSPEND rejection, STOP to DORMANT, and subsequent warm recovery.
The x86, PReP, and LEON3 numeric-recovery controls passed; they do not
directly assert the public FAULTED status. Ten focused QEMU checks
passed with their original transcripts. Direct RESUME coverage,
including periodic processes, and other fault classes remain open.

The opt-in `arinc653_error_faulted` reference-port probe creates its
reporter through APEX. After a numeric error, the handler checks the
public reporter ID and FAULTED status. START returns NO_ACTION, SUSPEND
returns INVALID_MODE, and STOP changes the worker to DORMANT. The
x86, PReP, and LEON3 probes and their unchanged application-error
controls all passed in QEMU (six checks). Together with the small-board
numeric fixture, this covers those state transitions on all six ports.
Direct RESUME coverage and other fault classes remain open.

### RESUME of a faulted process

Part 1-5 §3.3.2.7 permits RESUME for a FAULTED process even if it is
periodic. The reference probes now create a periodic reporter and verify
that RESUME returns NO_ERROR and changes its state to READY. The
STM32L475 and Pico 2 numeric fixtures verify the same transition for
their aperiodic reporters. The handler then stops the reporter and
verifies DORMANT, without letting it resume the faulting instruction.

Ten focused QEMU checks passed across the six targets with existing
transcripts. This verifies eligibility and state, not execution after
resumption. The opposite process types on each backend and other fault
classes remain unverified.

The opt-in `small-apex-numeric-periodic` fixture now verifies the
periodic exception on STM32L475 and both Pico 2 modes. Each handler
observes a 20 ms periodic reporter in FAULTED, resumes it to READY,
and stops it before it can retry the faulting instruction. The
aperiodic controls also passed (six QEMU checks). No kernel code or
expected output changed.

The opt-in `arinc653_error_faulted_aperiodic` fixture covers the
aperiodic case on x86, PReP, and LEON3 using the same assertions as the
periodic probe. All six reference QEMU runs passed with the existing
transcript. Both process types now have direct FAULTED-to-READY coverage
on all six targets. The handler stops the resumed worker before it
executes again; resumed execution and other fault classes remain open.

### Fresh process entry after stopping a faulted worker

The periodic and aperiodic reference probes now require the handler to
STOP the numeric-error reporter, verify DORMANT, START it, and finish via
STOP_SELF. The reporter must enter its entry point again with the same
public ID. Returning from the original faulting operation is a failure.
Both variants passed on x86, PReP, and LEON3 (six QEMU checks) with the
existing transcript. No kernel changes were needed. This is a fresh
START, not execution directly after RESUME.

On STM32L475 and both Pico 2 modes the fresh-entry probe initially
failed: the small-board dispatcher rejected START from the handler.
The APEX delayed-start syscall used by START now admits that caller
in NORMAL while retaining the existing native guard. The periodic and
aperiodic process-restart variants verify a fresh entry with the same
public ID. All twelve small-board QEMU checks passed, including the
unchanged warm partition-restart controls.

### Saved-context execution after RESUME

The opt-in Hazard3 `small-apex-numeric-resume` and
`small-apex-numeric-resume-periodic` probes issue the configured software
divide syscall directly. The error handler observes FAULTED, calls
RESUME, checks READY, and stops itself without stopping or starting the
reporter. The reporter continues after the syscall with the same public
ID. Calling the syscall directly avoids the compiler helper's deliberate
trap if it returns. Both QEMU probes and both fresh-entry controls
passed. This verifies saved-context execution after a software numeric
fault on Hazard3, not successful retry of a hardware faulting instruction
or execution after RESUME on the other five ports.

On STM32L475 and Pico 2 Cortex-M33, the opt-in
`small-apex-numeric-retry` and `small-apex-numeric-retry-periodic`
probes initially hit a kernel fault after the handler resumed the
worker. UsageFault entry had not saved a resumable worker context.
Configured divide recovery now validates the worker stack and saves
the exception context; other fault paths still discard it. Both
process types on each target retried the same divide and dispatched
the handler again without re-entering the worker. The handler then
stopped the process. This does not demonstrate successful division.

All ten numeric QEMU checks passed, including the process and
partition restart controls. The STM32 single-partition fault control
and Pico Cortex-M33 handler control also passed. The separate STM32
usage-fault control timed out on both the patch and parent 56391990.
The reference-port coverage is recorded below.

The opt-in `arinc653_error_fault_retry` and
`arinc653_error_fault_retry_aperiodic` probes now verify saved-context
execution on x86, PReP and LEON3. The second numeric fault must come
from the same worker without re-entering its entry point. The PReP
probes originally stalled: after being resumed, the saved kernel
continuation fell into the program-exception fallback loop. The
recognized numeric trap now returns through the existing exception
exit; unrecognized program exceptions still take the fallback path.
Both probes and both fresh-start controls passed on all three ports
(12 QEMU checks). Saved-context execution after RESUME is now verified
on all six targets for the configured numeric-fault paths, not for
other fault classes or successful completion of the faulting divide.

### Shared process-error record creation

Kernel-detected and application-raised process errors now use one
record writer. It initializes the thread, address and payload before
publishing the error kind; Cortex-M and Hazard3 no longer modify the
record after declaring a numeric fault. The host routing test, x86
application-error control and configured numeric-fault probes on all
six QEMU targets passed.

This still uses one pending record per partition. Part 1-5 §3.8.2.3
requires FIFO consumption and a fresh handler entry if errors remain
after the handler completes. Completion without calling
GET_ERROR_STATUS is a separate ILLEGAL_REQUEST case; it must not be
inferred solely from a nonempty backlog.

### Tracking GET_ERROR_STATUS per handler invocation

APEX GET_ERROR_STATUS now marks the current invocation as having
called it, even when it returns NO_ACTION. A native peek does not
mark it. The scheduler clears the marker on fresh handler activation,
and partition initialization and restart clear it too. Completing
without a read still reports ILLEGAL_REQUEST for an unread pending
error. Pending storage remains one record; the marker is independent
of that storage so a future nonempty FIFO will not imply an unread
handler invocation.

The host routing test covers the native peek, consuming read, and
empty APEX read. The unread and normal-completion probes passed on
all six QEMU targets, along with the x86 application-error control.

### Pending process-error FIFO groundwork

The bounded internal FIFO is host-tested for mixed numeric and binary
application reports, non-consuming peek, FIFO dequeue across wrap,
full-queue rejection without overwriting existing reports, and reset.
The routing host test still passes. The four-slot primitive is not yet
wired into partition runtime state or enabled in any deployment.
Overflow routing and backlog redispatch are not verified. In particular,
a STOP_SELF on x86 or PReP must switch away from the handler before its
saved initial context can be rebuilt.

### Runtime process-error FIFO and handler redispatch

Single-core partitions now retain four pending reports in arrival
order. APEX GET_ERROR_STATUS consumes the oldest report; the native
getter peeks. Partition restart resets the queue. A full push leaves
the queued reports intact and notifies partition HM with POK's
partition-handler error kind. This is POK's bounded overflow policy.
Multicore retains the existing single-record path.

On STOP_SELF with reports still pending, an APEX handler switches to
idle before the next election rebuilds its initial context. Completion
without calling GET_ERROR_STATUS still reports ILLEGAL_REQUEST for
the unread report. The opt-in arinc653_error_backlog probe seeds two
kernel reports through its test callback while the handler runs. The
guest consumes them in arrival order in two fresh invocations, and
the reporter does not run until the backlog is empty. The probe and
unread-error control passed on all six QEMU targets (12 checks); the
host FIFO and routing checks and the x86 application-error control
also passed. Overflow recovery, restart with queued reports, and
delivery from independent reporters remain unverified.

### Process-error FIFO overflow notification

The opt-in arinc653_error_backlog_overflow probe fills all four slots
and injects a fifth report. On all six QEMU targets, partition HM
receives exactly one partition-handler notification and returns.
The handler then consumes the original four reports in FIFO order in
fresh invocations; the rejected fifth report is not delivered, and
the reporter resumes only after the queue is empty. All 12 checks
passed, including the unchanged backlog controls. This verifies
notification and preservation, not a recovery action taken by the
overflow callback or partition restart with reports still queued.

### Warm restart with a full process-error FIFO

The opt-in arinc653_error_backlog_restart probe uses a configured
partition HM callback to take a warm restart on the fifth report.
On all six QEMU targets the old handler and reporter did not resume.
The fresh initializer observed WARM_START and HM_PARTITION_RESTART;
a new reporter delivered one application error, and the next
GET_ERROR_STATUS returned NO_ACTION, confirming the four old queued
reports were gone. The returning-overflow controls passed on all six
targets, and the existing application-error HM warm-restart controls
also passed on x86, PReP, and LEON3 (15 focused QEMU checks). No
production policy changed. Independent reporters and cold restart
with a full FIFO are not covered by this probe.

### Cold restart with a full process-error FIFO

The opt-in arinc653_error_backlog_cold_restart variant selects cold
recovery from the same full-FIFO notification. On all six QEMU
targets the old handler and reporter did not resume, the fresh
initializer observed COLD_START and HM_PARTITION_RESTART, and the
new handler consumed only the newly raised application error before
GET_ERROR_STATUS returned NO_ACTION. All twelve focused checks
passed, including the unchanged warm transcripts. No production
policy changed. The seeded backlog still does not verify errors
arriving from independent reporters.

### FIFO attribution from distinct reporters

The host routing test drives the real application and numeric error
writers with two distinct native reporter IDs before dispatch. The
handler consumes all three reports in arrival order with their
original IDs, message lengths and binary contents despite the sender
reusing its buffer. A rejected non-handler read and reset of a
different partition do not affect those reports. Both host tests
passed. The harness stubs scheduler activation, so this is not
end-to-end QEMU scheduling evidence for two independent reporters;
the six-target backlog probe uses kernel-injected reports instead.

### GET_TIME in YAML deployments

Part 1-5 §3.4.2.3 reads the system clock shared by the module.
The YAML guest generator emitted the APEX time API for arinc653_time,
but its kernel output did not enable GETTICK unless another feature
required it. The timing fixtures masked that mismatch with a Meson
override. The kernel generator now emits GETTICK when any partition
enables arinc653_time, and the FIFO/RR timing fixtures use that output
without the override. Generator doctests cover enabling the API
without requesting a timer, and all six reference fixture headers
emit GETTICK. Both scheduling variants pass on x86, PReP, and LEON3,
including the existing comparison with native clock readings.
Cortex-M and Hazard3 already expose their checked GETTICK path;
their runtime dispatch is unchanged. This check is not a two-partition
comparison of the shared clock.

### Module clock across two partitions

The opt-in arinc653_module_clock fixture enables arinc653_time in
both partitions without the Meson clock override. In the first
40 ms slot, partition 1 samples the clock after 15 ms. At its first
entry, partition 2 must already see module time in its own 40–80 ms
slot, rather than a clock reset at its entry. Each public sample
also has to fall between native clock reads in that partition.
Both markers appeared in order on all six QEMU targets. The
existing IDLE fixture and production timing code are unchanged.

### Blackboard redisplay before a granted reader resumes

The x86, PReP, and LEON3 lifecycle fixture now runs a second
two-reader pass for Part 1-5 §3.7.2.2.3. After the first display
grants both readers, the controller clears the board and resumes
one reader. That reader gets the first value. The controller then
displays a different value and clears again while the second reader
is suspended. Fresh polling still reports an empty board, but the
second reader gets the last written value on RESUME. All three
QEMU runs passed with unchanged transcripts. The original
same-display case still runs. This particular redisplay sequence
has not yet run on STM32L475 or either Pico 2 port.

The STM32L475 and both Pico 2 suspend fixtures now run the same
redisplay sequence in a second pass. Both readers first receive a
grant for 42 while suspended. Only the first reader resumes before
the controller displays 73 and clears the board again. The second
reader gets 73 on its own RESUME, and fresh polls see an empty
board. All nine small-board QEMU checks passed, including the
blocking and STOP controls. Redisplay coverage now spans all six
targets; no production code or expected transcripts changed.

### Nonpositive APEX buffer sends and handler-only small deployments

The shared capacity fixture now checks SEND_BUFFER with lengths
zero and negative one on both empty and full buffers. Both calls
return INVALID_PARAM, preserve occupancy and waiter counts, and
leave the valid 512-message FIFO sequence intact. The reference
legacy and reservation-backed variants matched their transcripts,
and all three small-board polling variants passed.

The small-board polling configuration exposed a build failure:
it enables APEX error handlers but not ordinary APEX workers.
The handler restart code needs an initial context in this profile
as well. The architecture declaration, thread field, and context
initialization now share that feature guard. The three polling
fixtures and three handler backlog controls passed with the fix.

## Single APEX backend migration

The target is one implementation of each implemented APEX service
across the six ports, not a common wrapper over two service
implementations. Native APIs and intentionally unimplemented APEX
services are separately inventoried. Preserve necessary platform
mechanisms: trap entry and result delivery, translation and validation
of user addresses, context frame construction and switching, tick
sources, and hardware transport. Those mechanisms should not choose
APEX return codes, deadlines, waiter order, or public process states.

| Family | Current split to remove | Boundary to preserve |
| --- | --- | --- |
| Partition, process and time | Generic syscall dispatch versus small-partition worker and dispatch helpers; keep the already shared scheduler and time rules | Trap return and context switching; per-port memory windows and stack layout |
| Health monitoring | Shared report/FIFO core with separate handler registration and restart dispatch | Fault decoding, context construction and restart execution |
| Events and semaphores | Lock objects versus direct event state; small ports already use the shared lock-object semaphore implementation | How a blocked syscall result reaches the saved context |
| Buffers and blackboards | Polling, event-backed and reservation-backed middleware paths; distinct copy-lock and cancellation mechanisms | Dispatch and memory checks; documented unsupported configurations and native callers |
| Sampling and queuing ports | Generic middleware port storage and flush versus direct small-port sampling and framed FIFO | Transport and partition-switch hooks, deployment wiring, and board memory limits |

Migrate in locally testable slices, but do not count a family as
unified until every configured implementation uses the same service
state machine and the redundant branch is removed. Establish a common
request/result boundary, bring events under one implementation, then
reuse that boundary for the other families. Retain the audit's shared
assertions and run the relevant six-target fixtures before removing an
old path. Finish by checking for remaining architecture-specific APEX
policy and rerunning the six-target regressions. No formal conformance
claim follows from the migration.

### Shared kernel APEX event latch

The two event implementations now store the UP/DOWN latch in the
same kernel lock object and use one implementation for set, reset,
and poll. This removes the reference guest latch and the small-port
latch array. Creation initializes the shared latch to DOWN; native
event signaling does not modify it.

The event lifecycle and recovery controls passed on all six QEMU
targets. Native x86 events and the tested x86 and small-board
blackboard controls also passed (17 focused checks total). Event
wait queues and blocked-call completion are still separate; this
change does not complete the event or broader APEX backend migration.

### Shared APEX event queue and blocked-call completion

STM32L475 and both Pico 2 ports now use the same event wait queue,
grant traversal, and wait-result cleanup as the reference ports.
Their separate waiter, timeout, and grant arrays are removed.
Reference synchronous continuations also use the common cleanup
routine. On deferred ports, the architecture adapter writes that
result into the elected thread's saved frame. The Cortex-M RESUME
adapter must save the caller's frame before scheduling; the new path
keeps that order.

All 20 focused QEMU checks passed across the six targets: event
lifecycle, small-board broadcast and warm restart, native x86
events, x86 recovery, and blackboard controls. The syscall-facing
adapters and guest event branches are still separate; those remain
work for the single-backend migration.

### One public APEX event backend

CREATE_EVENT uses the common lock-object allocator. SET_EVENT,
RESET_EVENT, WAIT_EVENT and GET_EVENT_STATUS now use one
lock-object request interface and one guest implementation on all
six ports. The event lock serializes latch checks with enqueue,
set with broadcast, and status with the waiter snapshot. The
small-port dispatcher validates the request and permits only the
public APEX event operations on its event objects. Deferred ports
still deliver the shared result through their saved frames.

All 23 focused QEMU checks passed, including event lifecycle,
broadcast, restart, native x86 events, blackboards and small-port
semaphores. Native event calls and private small-port middleware
event adapters remain, but the public APEX wrapper no longer
selects a backend by architecture. This does not unify the other
APEX service families.

### Small-port blackboards use the shared event interface

STM32L475 and both Pico 2 ports now send blackboard display, clear,
and wait requests through the same guest helper and kernel event
operations used by public APEX events. The native small-port
blackboard path still converts its microsecond timeout to
nanoseconds. The old private event wait, state, and status
selectors and the separate object-created array are removed.
Restart uses the existing common lock-object reset; it still
clears the per-thread pending state before reuse.

All 22 focused checks passed across the six QEMU targets,
including the small-port blocking, STOP, suspend and warm-restart
cases, plus the native x86 blackboard control. Blackboard
copy locking and the combined waiter-count query are not yet
unified across board profiles.

### Shared blackboard waiter query

Blocking APEX blackboards now use one lock-object operation to
query waiting processes. The caller supplies its display event and,
if present, its copy-lock semaphore. The single-core combined
query verifies both objects belong to the partition, samples one
tick, and counts each process at most once. Profiles without a
copy lock query only the display event; the polling profile still
has no waiters. The last private small-port event ABI is removed.

All 19 focused QEMU checks passed across the six ports. These
include the small-port mixed display/copy-lock case, suspension,
STOP and expiry, the reference lifecycle fixtures, and the native
x86 blackboard control. Blackboard copy locking and transfer paths
are still separate.

### Shared blackboard copy-lock profile on reference ports

With -Dapex_blackboard_shared_probe=true, the reference lifecycle
fixture uses the same blocking copy-lock and event transfer path
as STM32L475 and Pico 2. YAML allocates one display event and one
copy lock per board, and enables the clock required by blocking
blackboards. The opt-in fixture no longer supplies the clock or
blackboard library profile on the Meson command line.

Generator tests passed. The opt-in lifecycle fixture passed on
x86, PReP, and LEON3 with its original transcript, including
waiter expiry, clear, and redisplay. The x86 legacy lifecycle
and native middleware controls also passed. The opt-in does not
change existing APEX deployment defaults or remove the legacy
transfer path.

### Shared default for generated single-core blackboards

Generated single-core YAML deployments now select the shared
blocking blackboard path by default, with one display event and
one copy lock per board. Explicit single-thread polling,
blackboard_legacy_event, handwritten deployments, and the previous
multicore default are preserved. The reference lifecycle fixture
now uses the generated default rather than hand-counted event
slots or Meson overrides.

The PReP recovery fixture exposed a timeout-precedence mismatch:
a short APEX read on an empty board could return TIMED_OUT before
the kernel checked whether the handler could block. The shared
copy-lock path now passes the original absolute deadline to the
kernel event wait, which checks eligibility before expiry for a
would-block call. Native read timing is unchanged.

Generator tests and all 19 focused QEMU checks passed across the
six ports, including reference recovery, mutex and lifecycle
fixtures, small-board polling and blocking profiles, and the
handwritten native x86 control. Explicit legacy and polling
paths remain; this is not removal of all blackboard profiles.

### One small-port lock-object operation adapter

STM32L475 and both Pico 2 ports now validate and copy a lock-object
operation request once before dispatching it to the common kernel
implementation. The adapter still checks the partition feature mask,
allowed operations, and any nested buffer-ring address, and copies
query results back only on success. Object creation and trap-frame
handling are unchanged.

All 18 focused QEMU checks passed: event lifecycle and broadcast,
semaphore lifecycle and STOP, blackboard suspension, and buffer
copy-lock cancellation on each small port. Reference dispatch was
not changed or retested in this slice.

### One small-port lock-object creation adapter

STM32L475 and both Pico 2 ports now validate and copy one creation
request before selecting the event or semaphore kind and calling the
shared allocator. The adapter retains the partition feature masks,
standard locking-policy check, and semaphore discipline and count
bounds. It writes the object ID only on success. Reference dispatch
and the allocator are unchanged.

All 21 focused QEMU checks passed on the three affected ports:
event lifecycle and broadcast, semaphore lifecycle and STOP,
blackboard suspension, buffer copy-lock cancellation, and warm restart.

### Shared single-core APEX semaphore wait completion

The synchronous x86 and PReP wait continuations now use the same
completion routine as the deferred LEON3, Cortex-M and Hazard3 paths.
That routine removes an ungranted waiter, reports success or timeout,
and clears the wait state. The point at which the syscall result is
delivered remains port-specific. Native and multicore wait behavior
is unchanged.

All 28 focused QEMU checks passed across the six targets, including
APEX semaphore lifecycle and buffer reservation or copy-lock cases,
and the x86 native standalone semaphore control.

### Shared sampling read state transition

Generic and small-board sampling reads now share the routine that copies
the current payload, reports its actual length, and records the last-read
validity. An empty read returns length zero and invalid without copying.
Both paths use a tick sampled before copying. Endpoint and pointer checks,
storage, and publication transport remain port-specific.

The opt-in expiry probes passed on x86, PReP, and LEON3, along with the
native x86 middleware control and both Pico 2 sampling fixtures. The
isolated STM32L475 source-first image matched the known-good sampling
transcript and exited cleanly in direct QEMU. Its registered Meson test
selects a scheduler transcript, not the sampling transcript; neither that
verifier nor the checked-in schedule was changed.

### Shared sampling creation and write validation

The generic and direct sampling adapters now use the same checks for
creation size and refresh-period bounds, and for write length and
direction. Endpoint lookup, deployment-specific limits, guest address
checks, and sample transport remain in the adapters. Native sampling
write and creation entry points are unchanged.

All seven focused QEMU checks passed: the three reference expiry
probes, both Pico 2 sampling fixtures, the isolated STM32L475
source-first sampling run, and the x86 native middleware control.
The STM32 schedule and registered verifier were not changed.

### One guest APEX sampling request interface

All five public sampling calls now use one guest wrapper and a
fixed-layout request ABI across the six ports. The reference
dispatcher translates guest offsets and local middleware port IDs;
the small-board dispatcher uses its existing direct channels.
The five old reference-only APEX selectors are removed, so
reference APEX guests must be rebuilt with the kernel. Public
APEX signatures and native sampling syscall numbers are unchanged.
Storage and publication still use distinct implementations.

All seven focused QEMU checks passed: three reference expiry probes,
the native x86 middleware control, both Pico 2 sampling fixtures, and
the isolated STM32L475 source-first sampling transcript. The checked-in
STM32 schedule and verifier were not changed.

### Shared sampling read output layout

Both APEX sampling adapters now reject misaligned scalar outputs and
overlap among the payload, length and validity outputs before copying
data or changing last-read validity. Range and permission checks still
belong to the port adapters. Native reads are unchanged.

All six target fixtures verified that an overlapping payload and length
output returns INVALID_PARAM without changing the sentinel outputs.
The native x86 middleware control also passed. STM32L475 was verified
with the isolated source-first transcript; the checked-in schedule and
verifiers were not changed.

### Shared framed queue deadline validation

Reference framed sends and receives and the small-board blocking FIFO
now use one deadline calculation for polls, infinite waits and finite
APEX timeouts. Reference receive rejects an overflowing timeout before
acquiring the port lock, without attempting to release that lock.
Native byte-queue deadline arithmetic is unchanged.

All 17 focused QEMU checks passed across the six targets, including the
native x86 byte-queue control. PReP's first run failed the previously
observed source-status and frame-clear timing assertions; the unchanged
image passed on rerun.

### Shared framed queue wait admission

When a framed transfer cannot complete immediately, both backends now
apply the same order: return NOT_AVAILABLE for a poll, INVALID_MODE for
a caller that cannot block, or TIMED_OUT if the finite deadline has
already passed. Only an eligible wait with time remaining (or an
infinite timeout) enters the wait queue. The direct FIFO previously
relied on later completion to handle expiry before enqueue. Native
byte queues and the existing grant and trap-return paths are unchanged.

All 20 focused QEMU checks passed across the six targets, including the
small-board error-handler, deadline, suspension and sender-order probes
and the native x86 byte-queue control. The tests did not independently
force expiry in the interval between the initial deadline calculation
and queue admission.

### Shared framed queue waiter ranking

Both framed queue backends now compare waiters with one priority and
arrival-order rule. In PRIORITY mode, higher current priority wins;
equal priorities go to the earlier arrival. FIFO considers only
arrival order. Reference ports derive arrival rank from FIFO
traversal (and still take the head directly in FIFO mode), while
the small ports use rollover-safe ticket age. Eligibility,
reservation, and trap-return mechanisms are unchanged.

All 30 focused QEMU checks passed: FIFO receiver and sender order,
priority receiver and sender order, and equal-priority receiver
arrival order on each of the six targets.
