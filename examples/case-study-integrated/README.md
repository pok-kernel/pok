# Integrated: archived case study

The x86 and legacy PowerPC/PReP targets use the same AADL. The latter was
selected by replacing the x86 architecture and BSP properties, not by using
a separate scheduling or recovery model. See
[#190](https://github.com/pok-kernel/pok/issues/190).

**Disposition: historical reference only on both x86 and PowerPC/PReP.**
The AADL and C sources are preserved unchanged, including the timing,
memory-access and health-monitor annotations. This is no longer a runnable
example or part of the aggregate Make targets. `Makefile.legacy` records
the former build inputs; it is not a supported build path. There is no
Meson or QEMU target for either variant.

## Generation evidence

Ocarina 2021.1 rejects `Partition_Slots`, `Slots_Allocation`, `Access_Type`,
`HM_Errors` and `HM_Process_Recovery_Actions` in the shipped ARINC653
property set before either target reaches code generation.

A scratch generation probe supplied an explicit copy of Ocarina's
`arinc653.aadl` with declaration-only additions before `end ARINC653;`:

```aadl
Partition_Slots : list of Time applies to (processor);
Slots_Allocation : list of reference (virtual processor) applies to (processor);
Access_Type : enumeration (read, write, read_write) applies to (memory);
HM_Errors : list of ARINC653::Supported_Error_Code applies to (thread);
HM_Process_Recovery_Actions : list of enumeration (Warm_Restart) applies to (thread);
```

Pass that copy, not both ARINC653 property-set files, along with
`misc/aadl-library.aadl` and the model files listed in the historical `Makefile.legacy`.
With `-aadlv2 -f -g pok_c -k no-assert -k arinc653`, both targets generated.
The kernel deployment listed six round-robin partitions and retained the
inconsistent schedule (six 20 ms windows in a 100 ms major frame).
The Flight Director's generated handler paired `NUMERIC_ERROR` with
`POK_PARTITION_MODE_INIT_WARM`. This is evidence for the old generator's
recovery mapping, not verification that the current kernel successfully
performs that recovery. No preceding model annotations were deleted for
this probe. Without `-k arinc653`, the plain POK backend rejected the
unspecified partition scheduler; that is distinct from the original
ARINC653-flavored generation path.

## Requirements for reinstatement

Before wiring either target into a Make-free build, resolve which timing constraint
is authoritative and verify the resulting schedule. Preserve the observed
partition scheduling and Flight Director recovery contract, and verify
the memory-access policy rather than dropping the access annotations.
Neither target has been built or booted on the basis of this probe.

Apply the schedule preflight to each scratch target before attempting to
build it (set `out` to the target's scratch directory):

```sh
python3 build-aux/ocarina/check-schedule.py "$out/generated-code/cpu/kernel/deployment.h"
```

The generated header currently fails with a slot total of 120 against
a frame of 100 on both targets. The kernel itself rejects that mismatch
in `pok_sched_init`. Preserving six 20 ms windows implies a 120 ms frame;
preserving a 100 ms frame instead requires a revised allocation of the 100 ms
budget. Neither should be selected without a timing contract. A passing
schedule is only the first gate: the test
for a port must observe the Flight Director's numeric fault, a warm (not
cold) restart of that partition, and resumed work. Its code memory is
declared read-only and its data memory read/write; the generation probe
does not establish that either access policy is enforced.
