# ARINC 653 sampling between partitions

The sender creates an output port and periodically gets CPU time to send a
two-byte payload. The receiver checks the payload, length and validity before
shutting QEMU down. The kernel's port table in `ports.c` connects the two ports.
This is a hand-configured example; it does not depend on Ocarina.

```sh
meson setup build/sampling -Dpok_tests=arinc653_sampling
meson test -C build/sampling --print-errorlogs
```
