# POK

POK is an open-source partitioning microkernel for embedded systems, with
ARINC 653 examples. The quick start below targets 32-bit x86 in QEMU for
teaching and research; it does not require hardware virtualization or a GUI.

## Quick start (Ubuntu 24.04, x86-64 host)

```sh
sudo apt-get update
sudo apt-get install -y git build-essential meson ninja-build python3-yaml qemu-system-x86
git clone https://github.com/pok-kernel/pok.git
cd pok
meson setup build
meson test -C build --print-errorlogs
```

These are the same build and test commands CI runs. Ninja builds the
x86 test images in parallel; the tests boot them in QEMU and compare their
serial output with the expected results. Generated files stay in `build/`.

To build and run only hello-world, use a separate build directory:

```sh
meson setup build-hello -Dpok_tests=hello_world_shutdown_qemu
meson test -C build-hello --print-errorlogs -v
```

To run only the four-vCPU events test: `meson test -C build smp_events`.

See the [x86 build details](doc/meson-x86.md) and [migration verification matrix](doc/build-migration.md).

## Support and test coverage

| Path | Current verification |
| --- | --- |
| Single-CPU x86/QEMU, Meson | Build and runtime tests in CI on Ubuntu 26.04 |
| Four-vCPU x86/QEMU, Meson | SMP events, mutex and semaphore runtime tests in CI |
| [PowerPC/PReP](doc/meson-ppc.md) and [SPARC/LEON3](doc/meson-sparc.md) | Selected single-core QEMU deployments in CI |
| [ARM Cortex-M4 / B-L475E-IOT01A](doc/meson-arm.md) | Experimental Meson target; boot, scheduling, and MPU tests in QEMU |
| [ARM Cortex-M33 / Pico 2 (RP2350)](doc/meson-rp2350.md) | Experimental single-core port; UF2 hardware smoke test and Cortex-M33 QEMU CI coverage |
| [RISC-V Hazard3 / Pico 2 (RP2350)](doc/meson-rp2350.md#risc-v-hazard3) | Experimental single-hart port; UF2 build and RV32 QEMU CI coverage |
| AADL generation | [Selected Ocarina, RAMSES and Spar examples](doc/generator-support.md) run in CI |

See the [retirement decisions](doc/build-retirement.md) for historical build
paths and their replacements or documented limits.

See [CONTRIBUTING.md](CONTRIBUTING.md) for reviewer checks.

See the [project site](https://pok-kernel.github.io/) for more information.
Use the [GitHub issue tracker](https://github.com/pok-kernel/pok/issues) for bug
reports, questions and suggestions. Support requests and collaboration
proposals can be sent to `pok-maintainers@listes.telecom-paris.fr`.
