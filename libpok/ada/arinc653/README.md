# Ada 95 APEX bindings

The archive under `upstream/` is the unmodified publisher download
[ARINC 653 Part 1 Ada 95](https://www.aviation-ia.com/support-files/arinc653P1-ada95)
from Appendix D.2, supplied for [POK issue #30](https://github.com/pok-kernel/pok/issues/30).
It contains `ARINC653P1- Ada95.ads` (December 2019). Its archive SHA-256 is
`1f0b0caed8d3c2669067164eb6b3d8261ffc26d5bc15435b7187dc2175fc3e3f`.
No POK header or additional terms are applied to the archive.

Generate the separate GNAT source units outside the source tree:

```sh
misc/prepare-apex-ada95 build/apex-ada95
```

Add the generated directory to the Ada compiler search path. The default
uses the i386 ILP32 ABI with 32-bit C enums. For the bare-metal Arm EABI
with 8-bit C enums, use `--abi arm-eabi --gnatchop arm-eabi-gnatchop`.
This does not replace the STM32 lab's separate `Lab_APEX` binding.

The generator fills implementation-dependent ID types, corrects template
syntax and C import names, and adapts the name length and status records to
the current POK C ABI. It omits the partition status core-count field
because the existing C service does not populate it. The generated Ada
declarations do not implement any missing kernel services. The removed
legacy `APEX.Module_Schedules` spec was outside the Part 1 binding and
had no POK implementation.

`build-aux/test-apex-ada95` checks all generated units with i686 GNAT,
compiles the existing Ada sampling and threads examples, and links and
runs an i386 ABI probe. The probe exercises the real `GET_TIME` wrapper
with a test clock, and checks representative C imports and record
layouts with fixtures. It does not boot the legacy Ada samples in POK.
