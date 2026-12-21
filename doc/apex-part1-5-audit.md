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
