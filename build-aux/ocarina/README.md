# Ocarina data-arrays smoke test (x86/QEMU)

Install the pinned Ocarina with `build-aux/ocarina/install` and add its
`bin` directory to PATH. With the normal Meson/QEMU dependencies installed:

```sh
build-aux/ocarina/generate-data-arrays "$PWD/ocarina-data-arrays"
meson setup build-ocarina -Dpok_tests= -Docarina_output="$PWD/ocarina-data-arrays"
meson test -C build-ocarina --print-errorlogs ocarina_data_arrays
```

Use a new output directory when regenerating. Meson builds both partitions
and the kernel without invoking the generated Makefiles. The adapter assumes
the model's generated partition order (receiver, then sender) and converts
legacy millisecond schedule and partition timing values to nanoseconds.
The test requires three successive messages and a clean QEMU shutdown.
The legacy build check remains in CI.
