# ARINC 653 health monitoring on x86/QEMU

Run the Meson port without an AADL generator:

```sh
meson setup build-errors -Dpok_tests=arinc653_errors
meson test -C build-errors --print-errorlogs arinc653_errors
```

This example ports the numerical-error / warm-partition-restart path of
`model.aadl`. The sender queues two integers. On receiving 2, the receiver
causes a hardware divide error. Its ARINC 653 error handler checks the
reported numeric error and failed process, then requests a warm restart.

The serial test requires a second receiver initialization, receipt of 3
in the fresh receiver, and clean QEMU shutdown. The sender does not
resend either value. This relies on POK's current warm restart behavior:
it reloads the receiver image but keeps its queueing port and pending
message. A handler that merely logs the error does not pass.

The original AADL and RAMSES models remain as references. The other
legacy fault scenarios and generated recovery policies are not exercised
by this Meson example.
