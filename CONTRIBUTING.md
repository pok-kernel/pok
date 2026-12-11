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
commands and results in your pull request. For changes to legacy Make or
an architecture-specific path, say which toolchain and examples you tried;
a passing x86 test does not verify other targets.

The `Ocarina regression tests` check reports the combined result of the
four Ocarina matrix shards. The separate `AeroTech09 PowerPC PReP delivery`
check is advisory while the intermittent guest timeout in
[#214](https://github.com/pok-kernel/pok/issues/214) is investigated.
