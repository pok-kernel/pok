# Generator support and legacy tooling

The supported build is Meson/Ninja. Generator support is scoped to the
checked-in deployments and assertions in the [build verification matrix].
Passing one fixture does not establish support for arbitrary AADL models or
equivalence between generators.

| Generator | Maintained path | Scope |
| --- | --- | --- |
| Ocarina | [Pinned installer and example runner][ocarina] | AADL v2 with the pinned 2021.1 POK backend. The runner loads matching property sets, applies model-specific adaptations and passes generated sources to Meson, not generated Makefiles. CI checks selected x86, PReP and LEON3 deployments. This is not a generic replacement for every option of the Perl wrapper. |
| RAMSES | [Headless queuing runner][ramses] | The pinned OSATE/RAMSES combination generates the queuing deployment; Meson and QEMU verify delivery of 0, 1, 2. [#117] and [#118] cover this deployment only, not the other RAMSES models or Ocarina compatibility. |
| Spar | [Standalone CLI and regression runner][spar] | Optional x86 and [Cortex-M4](meson-arm.md#from-aadl-to-execution) prototype. The CLI accepts a qualified root and input files; CI runs nine x86 examples and one ARM example. Backend support is limited to the constructs used in those deployments, not the full AADL language. |

The default x86 build and tests do not require a generator. For a known
Ocarina deployment, with the pinned toolchain on PATH and normal x86 build
dependencies installed, run from the root with a new output directory:

```sh
build-aux/ocarina/test-examples "$PWD/ocarina-queueing" arinc653-queueing
```

The check requires ordered delivery of 0, 1, 2 and guest shutdown. See
the runner documentation for other fixtures and cross targets. Schedule
preflight checks generated slot metadata; neither it nor the MILS delivery
test verifies the historical REAL security policies or partition isolation.

## Caller inventory and dispositions

Retire means the workflow is outside maintained scope; the historical
implementation is available in the pre-removal tree linked from the
[retirement record](build-retirement.md) ([#123], [#124]). The maintained replacements below already have CI or explicit
acceptance checks. Do not copy the Perl scripts' toolchain discovery into
another wrapper.

| Entry point | Pre-removal callers | Disposition |
| --- | --- | --- |
| `misc/conf-env.pl` | Root Makefile: `configure`, `configure-xcov`, `configure-instrumentation`; historical guide. Emits `misc/mk/config.mk` for the recursive Make build. | Migrate retained toolchain and instrumentation functions to Meson, its cross files and the [instrumentation tools][instrumentation]. Retire the Make configurator with its callers; native XCOV/SPOQ and floppy workflows do not gain parity from this migration. |
| `misc/pok-toolchain.pl` | `misc/mk/examples.mk`; direct targets in debugging, middleware-buffer-timed and simulink; `testsuite/arinc653/test.sh` (invoked by its Makefile or by hand); historical guide. | Keep the supported generator adapters and their Meson/QEMU checks. Retire the Make-coupled wrapper and its old ARINC harness entry point with their callers. The retained per-example checks do not claim to reproduce the whole harness or its REAL validation. |
| `misc/arinc653-xml-conf.pl` | Historical user-guide command; no build or CI caller. | Retire standalone XML-to-C generation: there is no maintained Meson consumer for its partial output. Keep `misc/check-arinc653-config`, which tests schema validation only, with valid/invalid fixtures in CI ([#114]). |
| `misc/compare-scheduling-traces.pl` | Standalone command in its usage text; no build or CI caller. | Retire the historical comparator rather than port it without a maintained comparison workflow. Keep Cheddar architecture/event XML export; export and schedule preflight do not compare simulated and recorded traces. |
| `misc/get_ocarina.sh` (shell) | Historical user-guide install command; no CI caller. | Retire the unpinned snapshot downloader. Use the pinned source installer above, or the pinned CI toolchain image. |

These are all tracked Perl entry points. They are not invoked by the
maintained CI workflows.

## Historical reports

- [#4]: current Ocarina events and queuing fixtures pass; that does not
  diagnose every old Make/model syntax report.
- [#16]: closed; the retained buffer and blackboard fixtures verify payload
  delivery, not the historical toolchain's link behavior.
- [#28]: the reported snapshot downloader is obsolete. Use the pinned
  installer, not a repaired TuxFamily URL.
- [#29]: the runner loads the POK library and matching toolchain properties,
  and adapts schedule names where required by a known deployment. This
  does not resolve property lookup for an unspecified model/toolchain.
- [#32]: the Ocarina queueing runner explicitly supplies the pinned
  `arinc653.aadl` property set. The RAMSES queuing check uses a different
  model and does not resolve the reported older Ocarina invocation.
- [#71]: the report does not identify a reproducible model and toolchain
  combination. The pinned fixtures are evidence only for their own scope.

[build verification matrix]: build-migration.md
[ocarina]: ../build-aux/ocarina/README.md
[ramses]: ../build-aux/ramses/README.md
[spar]: ../build-aux/spar/README.md
[instrumentation]: meson-x86.md#coverage-and-profiling-migration-inventory
[#4]: https://github.com/pok-kernel/pok/issues/4
[#16]: https://github.com/pok-kernel/pok/issues/16
[#28]: https://github.com/pok-kernel/pok/issues/28
[#29]: https://github.com/pok-kernel/pok/issues/29
[#32]: https://github.com/pok-kernel/pok/issues/32
[#71]: https://github.com/pok-kernel/pok/issues/71
[#114]: https://github.com/pok-kernel/pok/pull/114
[#117]: https://github.com/pok-kernel/pok/pull/117
[#118]: https://github.com/pok-kernel/pok/pull/118
[#123]: https://github.com/pok-kernel/pok/issues/123
[#124]: https://github.com/pok-kernel/pok/issues/124
