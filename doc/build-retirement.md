# Legacy build retirement

This records the dispositions for the [original inventory][inventory]. The
[verification matrix](build-migration.md) gives reproduction commands and
distinguishes runtime tests from build evidence. Retiring a build path does not
delete the original models, payloads, or test data, and does not resolve
historical bugs. The pre-removal tree is available at [d837c6b][legacy].

## Example dispositions

| Inventory entries | Disposition |
| --- | --- |
| `arinc653-blackboard`, `arinc653-buffer`, `arinc653-errors`, `arinc653-events`, `arinc653-queueing`, `arinc653-sampling`, `arinc653-threads` | Retain the verified Ocarina or handwritten deployments. Numeric-error warm restart does not replace all original fault policies. Retain the separate RAMSES queuing smoke test; the RAMSES blackboard, buffer, errors and events models remain references, not supported generator entry points. |
| `data-arrays`, `data-arrays2`, `debugging`, `exceptions-handled`, `libmath`, `partitions-scheduling`, `partitions-threads` | Retain the Meson/Ocarina paths, including CPU-default checks, PReP scheduling and payload checks. |
| `events`, `mutexes`, `mutexes-timed`, `semaphores` | Retain the standalone Meson demos and behavioral checks. The Meson suite replaces the old x86 and four-vCPU Avocado runners. |
| `middleware-blackboard`, `middleware-buffer`, `middleware-buffer-timed`, `middleware-queueing`, `middleware-queueing-timed`, `middleware-sampling` | Retain the generated fixtures and all five handwritten `local_impl` variants on Meson. |
| `ada-runtime`, `esterel`, `heterogeneous-partitions` (both deployments), `lustre-academic`, `simulink` | Retain the verified deployments. Historical Esterel and Simulink regeneration is outside scope: only the C integration is available here. The freestanding Ada probe is not a full runtime. Keep the two legacy `sample-ada` variants as source references without supported builds; do not treat the C tests as Ada parity or change the licensing disposition ([#30]). |
| `network`, `case-study-mils`, distributed `case-study-osadl11` | Retain the two-node QEMU/NE2000 payload tests over private sockets. Retire the old TAP-oriented Make entry points. MILS delivery does not verify isolation. |
| `case-study-aerotech09`, `case-study-osadl11`, `case-study-ardupilot`, `case-study-sigada09` | Retain the verified Meson/Ocarina variants listed in the matrix. Retain AeroTech09 PReP as advisory ([#214]), not a Make fallback: the pinned-toolchain comparison under [#121] found no working legacy behavior missing from Meson. |
| `case-study-fcc`, `case-study-integrated` | Both nodes/variants are archived model references ([#224], [#222]); no payload or recovery parity. Their documented schedule defects and missing runtime evidence preclude claiming supported deployments. |

## Other workflows

- **Architectures:** retain x86, including four-vCPU fixtures, and the
  single-core PowerPC/PReP and SPARC/LEON3 QEMU paths. Retire legacy ROM,
  TSIM, GRUB/floppy and hardware-install targets, not the architecture
  sources. They are outside the emulated ELF workflow; there is no
  hardware-equivalence claim. The legacy ARM build path ([#13]) remains
  retired. The experimental Meson ports for [STM32 Cortex-M4](meson-arm.md)
  and [Pico 2 Cortex-M33](meson-rp2350.md) are separate, maintained build paths.
- **Guides and packaging:** retain the standalone PDF/HTML guide and Doxygen
  builds and reproducible Git source archive. Doxygen PDF may use its own
  generated Makefiles. Retire the POK Make wrappers and legacy release targets.
- **Instrumentation:** retain Cheddar XML export and the fixture-scoped QEMU
  instruction coverage and execution counts. Retire the old XCOV/Couverture
  and SPOQ wrappers because they depend on external emulator/tooling contracts
  outside the supported QEMU setup. No native trace, all-example coverage,
  duration-histogram, live visualization or segment tracking replacement is
  claimed ([#165]).
- **Generators and configuration:** see [generator support](generator-support.md)
  for all four Perl tools, the old installer and their callers. Retain XML
  schema validation and Meson deployment generation, not XML-to-C, the old
  Make-based ARINC harness, or Cheddar trace comparison. Preserve historical
  inputs. RAMSES uses an empty compatibility marker in its temporary target
  tree, not the POK configurator or generated Make rules.
- **CI:** retain style, headers, security audit, utilities, compile and
  behavioral checks in the [verification matrix](build-migration.md).
  The data-arrays test checks missing CPU properties without a Make fallback.

[legacy]: https://github.com/pok-kernel/pok/tree/d837c6b42b7db53fd98e5b37e8ab7ac00a810575
[inventory]: https://github.com/pok-kernel/pok/issues/120#issuecomment-7520141045
[#13]: https://github.com/pok-kernel/pok/issues/13
[#30]: https://github.com/pok-kernel/pok/issues/30
[#121]: https://github.com/pok-kernel/pok/issues/121
[#165]: https://github.com/pok-kernel/pok/issues/165
[#214]: https://github.com/pok-kernel/pok/issues/214
[#222]: https://github.com/pok-kernel/pok/pull/222
[#224]: https://github.com/pok-kernel/pok/pull/224
