# Ocarina smoke tests (x86/QEMU)

Install the pinned Ocarina with `build-aux/ocarina/install` and add its
`bin` directory to PATH. With the normal Meson/QEMU dependencies installed:

Run the same suite as CI from the repository root:

```sh
build-aux/ocarina/test-examples "$PWD/ocarina-tests"
```

The output directory must be new. Pass example names after the directory to
run only those examples. The suite covers array delivery and CPU defaults,
partition/thread startup and allocation, exception recovery, buffer and
blackboard payload delivery, event delivery, and inter-partition queuing and sampling. Each test has its own build
directory; no generated Makefiles are invoked.

## Data arrays, step by step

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
The legacy POK Make build is no longer run in CI.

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
