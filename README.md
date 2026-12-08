# POK

POK is an open-source partitioning microkernel for embedded systems, with
ARINC 653 examples. The quick start below targets 32-bit x86 in QEMU for
teaching and research; it does not require hardware virtualization or a GUI.

## Quick start (Ubuntu 24.04, x86-64 host)

```sh
sudo apt-get update
sudo apt-get install -y git build-essential mtools perl libxml-libxml-perl \
    libxml-simple-perl libfile-copy-recursive-perl bc qemu-system-x86
git clone https://github.com/pok-kernel/pok.git
cd pok
./misc/smoke-x86
```

The script configures and builds the hello-world partition, boots it in QEMU,
and checks that it prints `Hello, World!` and shuts down. CI runs the same
script. To run the broader x86 unit-test suite on the same host:

```sh
sudo apt-get install -y python3-venv
python3 -m venv venv
venv/bin/pip install -r misc/requirements.txt
PATH="$PWD/venv/bin:$PATH" make -C testsuite/unitary_tests check
```

See the [project site](https://pok-kernel.github.io/) for more information.
Use the [GitHub issue tracker](https://github.com/pok-kernel/pok/issues) for bug
reports, questions and suggestions. Support requests and collaboration
proposals can be sent to `pok-maintainers@listes.telecom-paris.fr`.
