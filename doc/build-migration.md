# Build migration verification

This records the retained workflows for [#121]. Start from a clean checkout
and use fresh output directories. None of the checks below requires POK's
Makefiles or `make configure`. The [original inventory][inventory] includes
historical entry points and failures; an old build failure is not a retirement
decision.

| Workflow | Reproduction and acceptance |
| --- | --- |
| x86 examples and unit tests | Follow the [quick start](../README.md). Meson builds the images; QEMU checks serial output and guest behavior. This includes the standalone events, mutex, timed mutex and semaphore demos, the four-vCPU SMP fixtures, ARINC 653 numeric-error warm restart, and all five handwritten local middleware variants. |
| Ocarina deployments | Use the [Ocarina runner](../build-aux/ocarina/README.md). The CI shards assert behavior for the elementary, middleware, heterogeneous and integrated deployments. Data-arrays also checks that the generator omitted CPU count and affinity before booting with the defaults. The legacy Ada sampling and threads variants are not covered by the C deployment tests. |
| Networking and distributed deployments | Use the [two-node runner](../build-aux/ocarina/README.md) for network, distributed OSADL11 and MILS. QEMU verifies payload delivery over a private Unix socket. The MILS test does not verify isolation. |
| RAMSES and Spar | Follow the [RAMSES](../build-aux/ramses/README.md) and [Spar](../build-aux/spar/README.md) runners. CI checks the RAMSES queuing deployment and selected Spar x86 deployments, not generator-wide parity. |
| PowerPC/PReP | Follow the [PReP build instructions](meson-ppc.md) and Ocarina runner. QEMU 40p checks hello-world, data-arrays2 and OSADL11 payloads, and RMS/RR partition scheduling. AeroTech09 delivery is tested in an advisory job because of intermittent timeouts ([#214]). |
| SPARC/LEON3 | Follow the [LEON3 build instructions](meson-sparc.md) and Ocarina runner. CI boots hello-world and checks representative payloads for both AeroTech09 and OSADL11. This is not hardware or whole-case-study equivalence. |
| Guides and API reference | Use the [PDF/HTML guide builder](guides.md) and [Doxygen targets](reference.md). Check that both guides and the kernel/libpok references produce nonempty output in each requested format. PDF reference generation uses Doxygen-generated Makefiles only. These are local acceptance checks, not CI gates. |
| Source packaging | Use [package-source](packaging.md). CI compares two archives of the same commit byte-for-byte, then builds and boots hello-world from the extracted tree. This does not publish an archive. |
| Configuration tools | The utility job runs the Meson generator self-tests and checks XML validation for valid and invalid fixtures. Validation is not XML-to-deployment generation. |
| Instrumentation | See the [coverage and profiling inventory](meson-x86.md#coverage-and-profiling-migration-inventory). CI checks x86 instruction-coverage reports and syscall counts. The Cheddar workflow produces architecture and scheduling-event XML; it does not measure duration. |

## Boundaries and follow-ups
See the [retirement decisions](build-retirement.md) for the disposition of
each inventory family.

- FCC and Integrated are archived ([#224], [#222]), not verified Meson
  replacements. The ARINC 653 recovery test covers a numeric error and warm
  restart, not every original fault or generated recovery policy.
- Esterel and Simulink checks use checked-in C; they do not prove historical
  source regeneration. The Ada runtime fixture links only the code it needs.
- Native XCOV traces and the all-example sweep, and SPOQ duration histograms,
  live visualization and segment tracking, have no verified replacement here.
## AeroTech09 and OSADL11 architecture coverage

All four variants in [#193] are generated with Ocarina, built with Meson
and booted in QEMU CI without the legacy POK Make build.

| Case study | PowerPC/PReP | SPARC/LEON3 |
| --- | --- | --- |
| Single-node OSADL11 | Checks reception of value 1 ([#195]). | Checks ordered payloads ([#219]). |
| AeroTech09 | Checks orders 0–3 and a temperature sample ([#201]); advisory while [#214] is open. | Checks ordered commands and fresh sampled temperatures ([#219]). |

These are representative payload checks, not whole-case-study or hardware
validation. Closing [#193] does not resolve the intermittent PReP timeout
or change which CI checks are required.

## Legacy build retirement

The POK Make build and Perl glue were removed in [PR #233][remove-make].
The [retirement tracker][#119] covers the [inventory][inventory], retained
workflows ([#121]), [generator and Perl dispositions](generator-support.md)
([#122]), retirement decisions ([#123]) and removal ([#124]). Historical
example sources remain subject to the dispositions above; their presence does
not imply support for their original build or generation paths.

[remove-make]: https://github.com/pok-kernel/pok/pull/233

[#119]: https://github.com/pok-kernel/pok/issues/119
[#121]: https://github.com/pok-kernel/pok/issues/121
[#122]: https://github.com/pok-kernel/pok/issues/122
[#123]: https://github.com/pok-kernel/pok/issues/123
[#124]: https://github.com/pok-kernel/pok/issues/124
[#193]: https://github.com/pok-kernel/pok/issues/193
[#214]: https://github.com/pok-kernel/pok/issues/214
[#222]: https://github.com/pok-kernel/pok/pull/222
[#224]: https://github.com/pok-kernel/pok/pull/224
[inventory]: https://github.com/pok-kernel/pok/issues/120#issuecomment-7520141045

[#195]: https://github.com/pok-kernel/pok/pull/195
[#201]: https://github.com/pok-kernel/pok/pull/201
[#219]: https://github.com/pok-kernel/pok/pull/219
