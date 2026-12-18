# Contributing to POK

Run the supported x86/QEMU tests on Ubuntu 26.04:

```sh
sudo apt-get install build-essential meson ninja-build python3-yaml qemu-system-x86 clang-format-21
meson setup build
meson test -C build --print-errorlogs
python3 misc/gen_dependencies --test
python3 misc/gen_deployment --test
misc/fix-style --check
misc/update-headers --check
```

Use a separate Meson build directory for each configuration. Include the
commands and results in your pull request. For changes to an architecture-specific path, say which toolchain and examples you tried;
a passing x86 test does not verify other targets.

The `Ocarina regression tests` check reports the combined result of the
four Ocarina matrix shards. The separate `AeroTech09 PowerPC PReP delivery`
check is advisory while the intermittent guest timeout in
[#214](https://github.com/pok-kernel/pok/issues/214) is investigated.

### Handwritten middleware examples

The default x86/QEMU tests include five `local_middleware_*` cases, built
from the handwritten `examples/middleware-*/local_impl` sources and their
parent example's payload callbacks. Neither Make nor Ocarina is used. Run them
with `meson test -C build 'local_middleware_*' --print-errorlogs`.

The tests check blackboard overwrite, persistent reads and clear; buffer FIFO
and empty state; queueing FIFO and nonblocking empty reads; timed queueing
full-send and empty-receive timeouts plus delivery; and sampling overwrite, freshness and expiry. To build
the continuous demos rather than the bounded test images, configure a separate
build directory, for example:

```sh
meson setup build-middleware-demo -Dpok_tests= -Dpok_examples=middleware-buffer
meson compile -C build-middleware-demo
qemu-system-i386 -display none -monitor none -serial stdio -nic none \
  -kernel build-middleware-demo/example-middleware-buffer-pok.elf
```

See the [ARINC 653 Part 1-5 baseline](doc/apex-baseline.md) for the service
matrix and fixture requirements.
