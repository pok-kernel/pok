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

## Partition and thread startup

```sh
build-aux/ocarina/generate-example partitions-threads "$PWD/ocarina-threads"
meson setup build-ocarina-threads -Dpok_tests= -Docarina_example=partitions-threads -Docarina_output="$PWD/ocarina-threads"
meson test -C build-ocarina-threads --print-errorlogs ocarina_partitions_threads
```

The smoke test checks the generated thread-start callback, execution in
both partitions, and allocation, writes and frees in the second partition.

## Exception recovery

```sh
build-aux/ocarina/generate-example exceptions-handled "$PWD/ocarina-exceptions"
meson setup build-ocarina-exceptions -Dpok_tests= -Docarina_example=exceptions-handled -Docarina_output="$PWD/ocarina-exceptions"
meson test -C build-ocarina-exceptions --print-errorlogs ocarina_exceptions_handled
```

The test triggers an x86 divide exception on message 2. It requires the
generated handler to restart the receiver partition and the restarted
receiver to process message 3. Empty queue polls are skipped rather than
dispatching the receiver callback with an uninitialized value.
