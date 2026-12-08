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

These are the same build and test commands CI runs. Ninja builds the eight
x86 test images in parallel; the tests boot them in QEMU and compare their
serial output with the expected results. Generated files stay in `build/`.

To build and run only hello-world, use a separate build directory:

```sh
meson setup build-hello -Dpok_tests=hello_world_shutdown_qemu
meson test -C build-hello --print-errorlogs -v
```

See [build details and the legacy Make path](doc/meson-x86.md).

## Support and test coverage

| Path | Current verification |
| --- | --- |
| Single-CPU x86/QEMU, Meson | Build and runtime tests in CI on Ubuntu 24.04 |
| Legacy x86 Make | CI compiles the mutex, semaphore, and event examples |
| SMP, other architectures, and AADL/XML code generation | Legacy paths; no routine end-to-end CI coverage |

Legacy Make is transitional. Remove it once workflows we intend to support
have a verified Meson replacement; explicitly retire the rest.

See [CONTRIBUTING.md](CONTRIBUTING.md) for reviewer checks.

See the [project site](https://pok-kernel.github.io/) for more information.
Use the [GitHub issue tracker](https://github.com/pok-kernel/pok/issues) for bug
reports, questions and suggestions. Support requests and collaboration
proposals can be sent to `pok-maintainers@listes.telecom-paris.fr`.
